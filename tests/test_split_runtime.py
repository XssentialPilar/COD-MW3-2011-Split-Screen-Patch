"""Exercise the staged PE's presentation and native runtime adapters in x86."""
import argparse
import struct

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDI, UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)

from test_split_player_context import Game
from build_input_test import ARMORY_OFFSET, MENU_OWNER_OFFSET, SPLIT_COMPOSITOR_ENTRY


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

def test_guest_hud(path):
    g = Game(path)
    host = g.arena + 0x21000
    guest = host + 0x2298
    init = g.target(0x485B59)
    g.cpu.mem_write(0x40FA00, b"\xb8\x42\0\0\0\xc3")  # displaced native call
    g.put(0x1C0041C, g.source)
    g.put(g.source+12, g.source+20)
    for seats, remote in ((1,0), (2,1)):
        g.put(0x9310F0, seats)
        g.put(0xA98AAC, remote)
        g.put(guest+0xA38, 77)
        assert g.call(init)==0x42 and g.word(guest+0xA38)==77
    g.put(0xA98AAC, 0)
    for count in (0, 641):
        g.put(host+0xA38, count)
        g.call(init)
        assert not g.word(guest+0xA38)
    for m in (g.model, g.model+0x1000):
        data, table, item = m+0x200, m+0x400, m+0x500
        g.put(guest, 1)
        g.put(host+0xA38, 1)
        g.put(host+0x38, m)
        g.put(m, data)
        g.put(m+4, m+0x300)
        g.cpu.mem_write(m+0x300, b"pause_blur\0")
        g.put(data+0x14, 0x4099999A)
        g.put(data+0x6C, 33)
        g.put(m+0x4C, 4)
        g.put(m+0xA8, 1)
        g.put(m+0xAC, table)
        g.put(table, item)
        g.put(item+0xEC, m)
        g.put(item+0x48, 4)
        assert g.call(init)==0x42
        assert g.word(guest)==0 and g.word(guest+0xA38)==1
        gm = g.word(guest+0x38)
        gi = g.word(g.word(gm+0xAC))
        assert gm!=m and g.word(gm)!=data and g.word(gm+0xAC)!=table
        assert gi!=item and g.word(gi+0xEC)==gm and g.word(gm+4)==m+0x300
        for context, expected in ((host,0x4099999A),(guest,0)):
            g.cpu.reg_write(UC_X86_REG_ESI,context)
            g.call(0x620470)
            assert g.word(context+0x34)==expected
        g.call(0x421660,0,gm)
        assert not g.word(g.word(gm)+0x6C) and g.word(data+0x6C)==33
        g.call(0x4863E0,0,gi,4)
        assert not g.word(gi+0x48) and g.word(item+0x48)==4
        g.cpu.mem_write(m+0x300,b"weaponinfo\0")
        g.call(init)
        assert g.call(0x44C860,guest,g.word(guest+0x38)) & 255
        g.put(m+0xA8,0xFFFFFFFF)
        g.call(init)
        assert g.word(guest+0xA38)==0
    print("PASS: guest HUD registration, replay, private visibility, native pause blur and solo isolation")


def test_guest_inventory(path):
    g = Game(path)
    g.put(g.source+0x104,1)
    g.put(g.source,100)
    g.op(0,g.source)
    g.put(0xA86ABC,g.model)
    g.put(g.model+12,0x41F00000)  # 30 seconds
    g.put(0x9950C8,123)
    g.put(0x9950D4,456)
    for now, hud, stamp in ((100,0,0),(200,1,200),(15199,1,200),
                            (15200,1,15200),(29550,1,15200),(30200,1,30200)):
        g.put(0x984B78,now)
        g.put(g.guest_field(0x9945A4),hud)
        assert g.op(1)
        assert g.word(g.guest_field(0x9950C8))==stamp
        assert g.word(g.guest_field(0x9950D4))==stamp
        g.op(2)
        assert (g.word(0x9950C8),g.word(0x9950D4))==(123,456)
    print("PASS: native guest inventory and equipment clock through idle timeout, host untouched")
    g.put(0x9950cc,113)
    g.put(0x9950c0,221)
    for now,stance,stamp in ((30300,2,30300),(30400,2,30300),(30600,1,30600),(30800,0,30800)):
        g.put(0x984b78,now)
        g.put(g.guest_field(0x984b94),stance)
        assert g.op(1)
        assert g.op(26)==stance
        assert g.word(g.guest_field(0x9950cc))==stamp
        assert g.word(g.guest_field(0x9950c0))==stamp
        g.op(2)
        assert (g.word(0x9950cc),g.word(0x9950c0))==(113,221)
        assert g.op(26)==g.word(0x984b94)&3
    print("PASS: independent native stance and compass clocks on crouch, hold, prone and stand")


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
        for base in (0xB4DC90,0xB4DD00,0xB4DD70):
            pair(base,w/640,h/480)
            pair(base+8,w/640,h/480)
            pair(base+16,640/w,480/h)
            pair(base+32,w,h)
            pair(base+56,0.02*w,0.02*h)
            pair(base+64,0.98*w,0.98*h)
        g.call(entry,4)
        for base in (0xB4DC90,0xB4DD00,0xB4DD70):
            sx,sy,fx,fy,ix,iy=struct.unpack("<6f",g.cpu.mem_read(base,24))
            assert abs(sx-sy)<1e-5 and abs(sx-min(w/640,h/480))<1e-5
            assert abs(fx-w/640)<1e-5 and abs(fy-h/480)<1e-5
            assert abs(ix*sx-1)<1e-5 and abs(iy*sy-1)<1e-5
            left,=struct.unpack("<f",g.cpu.mem_read(base+104,4))
            assert abs(left+320*sx-w/2)<.001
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
            assert abs(sx - min(w/640, 1.36 * min(w/640, rows/480))) < 0.00001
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


def test_desktop_owner(path):
    from build_input_test import MENU_DATA_OFFSET
    g=GuestKeyboard(path)
    base=g.arena+MENU_DATA_OFFSET
    pc=base+ARMORY_OFFSET+0x207200
    host=g.command+0x100
    view=host+0x40
    pad=g.source
    port=pad+0x950
    for a,v in ((base+40,5),(0x9310f0,2),(0x1e02b0c,4),(g.arena+0x8190,6),
                (pad,port),(pad+116,1),(0x1e06e88,123),(host,123)):
        g.put(a,v)
    buttons=second_buttons=0
    axes=(0,0)
    def poll(cpu,address,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        port_index=g.word(sp+4)
        assert port_index in (0,1)
        report=second_buttons if port_index else buttons
        cpu.mem_write(g.word(sp+8),struct.pack('<IHBBhhhh',1,report,0,0,*axes,0,0))
        cpu.reg_write(UC_X86_REG_EAX,0)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+12)
    g.cpu.hook_add(UC_HOOK_CODE,poll,begin=port,end=port)
    def menu(flags,other=0):
        g.put(pad+164,0)
        return g.call(g.entry,0,0,0,pad,other,16,0xA0000002|flags,0)
    menu(0)
    assert not g.word(pad+56)
    buttons=0x1000
    menu(1,5)
    assert g.word(pad+56)==1
    assert (menu(1025)>>8)&255==0  # owning pad cannot join itself
    assert (menu(1)>>8)&255==1     # the keyboard host can invite that pad
    assert g.word(pad+56)==0
    g.put(pad+116,3)
    buttons=0x4000
    menu(0)
    assert g.word(pad+56)==1
    buttons,second_buttons=0,0x4000
    menu(0)
    assert g.word(pad+56)==2
    g.put(pc+8,2)
    buttons=second_buttons=0x1000
    assert (menu(1025)>>8)&255==1 and g.word(pad+56)==2
    assert (menu(1)>>8)&255==3 and g.word(pad+56)==0
    g.put(pc+8,0)
    g.put(pad+116,1)
    print("PASS: active second pad takes the frontend, PC host frees both pads for guest registration")
    events = []
    def queue(cpu, addr, size, user):
        sp = cpu.reg_read(UC_X86_REG_ESP)
        events.append((g.word(sp+12), g.word(sp+16)))
        cpu.reg_write(UC_X86_REG_EIP, g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP, sp+4)
    g.cpu.hook_add(UC_HOOK_CODE, queue, begin=0x492e90, end=0x492e90)
    def sample(x, y, bits=0, flags=0):
        nonlocal axes, buttons
        axes, buttons = (x, y), bits
        events.clear()
        menu(flags)
        assert all(events[i:i+2] == [(events[i][0], 1), (events[i][0], 0)]
                   for i in range(0, len(events), 2))
        return [k for k, down in events if down]
    sample(0, 0)
    assert sample(25000, -27000) == [0x9b], events
    assert sample(26000, -25000) == [], events
    assert sample(31500, -22000) == [0x9d], events
    sample(0, 0)
    assert sample(-30000, 0, 2) == [0x9b], events
    assert sample(0, 0, 3) == [], events
    assert sample(0, -25000, 0x1000) == [13], events
    sample(0, 0)
    assert sample(0, 0, 1, 1025) == [0x9a], events
    assert sample(0, 0, 0x1000, 1025) == [], events
    assert sample(0, 0, 0x1000) == [], events
    print("PASS: diagonal input, axis changes, D-pad priority and single confirmation across registration")
    def publish(x,y,keys):
        g.cpu.mem_write(view,struct.pack('<ff',x,y))
        g.put(host+4,keys)
        g.cpu.mem_write(host+28,struct.pack('<bb',96,-42))
        g.call(g.entry,host,view,view+16,pad,5,16,0x80000008,0)
        assert not g.word(host+28)
        assert struct.unpack('<ff',g.cpu.mem_read(view,8))==(10.,20.)
    g.cpu.mem_write(pc,struct.pack('<ff',10.,20.))
    publish(12,24,0x18)
    assert g.word(host+4)==0x400 and g.word(pc+8)==1
    buttons=0
    publish(9,23,1)
    assert g.word(host+4)==0
    assert g.frame()==(96,-42) and g.word(g.command+4)==0x19
    assert struct.unpack('<ff',g.cpu.mem_read(g.view,8))==(1.,7.)
    assert g.frame()==(0,0) and not g.word(g.command+4)
    assert not g.key(0x26,0x48,True,True)
    assert not g.key(0x1b,1,False,True) and g.word(pad+216)==5
    # Test the real binding formatter, including a non-default key in
    # client 0's table. A request from view 2 must resolve through it.
    g.put(0xa98e4c+12*ord('k'),80)
    g.put(g.arena+0x33000+176,2)
    g.cpu.mem_write(0x4bea00,b'\x8b\x44\x24\x04\x8b\x54\x24\x08\x89\x02\xc3')
    g.cpu.mem_write(g.model,b'skip\0')
    assert g.call(g.target(0x61f70c),1,g.model,g.model+128)==1
    assert g.word(g.model+128)==ord('k')
    assert g.call(g.target(0x61f6c7),1,g.model,g.model+128)==1
    assert g.word(g.model+128)==ord('k')
    print("PASS: J2 PC HUD resolves a remapped key through the native keyboard binding table")
    g.call(g.target(0x438eb9),0,1)
    assert g.word(pc+20)==1
    g.put(base+MENU_OWNER_OFFSET,2)
    publish(18,40,1)
    assert g.frame(ui=True)==(0,0) and not g.word(pc+20)
    assert struct.unpack('<ff',g.cpu.mem_read(g.view,8))==(1.,7.)
    print("PASS: J1 pad + J2 native keyboard and mouse, merged deltas, no crossover, menu, pause and cycle")


def test_short_guest_press(path):
    g=GuestKeyboard(path)
    g.put(0x9310f0,2)
    g.put(0x1e02b0c,4)
    events=[]
    def ready(cpu,address,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        events.append((g.word(sp+4),g.word(sp+8)))
    g.cpu.mem_write(0x4af140,b'\xc3')
    g.cpu.hook_add(UC_HOOK_CODE,ready,begin=0x4af140,end=0x4af140)
    assert g.key(0x6f,0x35,True,True) and g.key(0x6f,0x35,True,False)
    g.frame()
    g.frame()
    assert events==[(1,80)],events
    # GuestKeyboard supplies its own input block. Publish that seat to the renderer.
    g.put(g.arena+0x33000+560+188,g.word(g.source+188))
    g.put(g.arena+0x8190,6)
    g.put(g.arena+0x33000+176,2)
    g.cpu.mem_write(g.model,b'skip\0')
    assert g.call(g.target(0x61f70c),1,g.model,g.model+128)==1
    assert bytes(g.cpu.mem_read(g.model+128,6))==b'NUM /\0'
    print("PASS: shared keypad ready binding, one event per tap and J2 label")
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


def test_campaign(path):
    g=GuestKeyboard(path)
    g.cpu.mem_write(g.arena+0x33000+560,bytes(g.cpu.mem_read(g.source,240)))
    ui=g.arena+0x3d400
    state=ui+MENU_OWNER_OFFSET+0x30
    guest,host=0x1197d48,0x1197ad8
    ps,qs=0x1381d48,0x138ce0c
    g.put(0x1e06e80,g.model)
    g.put(g.model+12,g.model+0x100)
    g.cpu.mem_write(0x549a7b,b'\x58\xc3')
    g.cpu.mem_write(0x4fc8e0,b'\x31\xc0\xc3')
    for route,slot,online,level,pair in [(0,1,0,b'sp_ny_manhattan',False),
                                       (1,1,0,b'sp_ny_manhattan',False),
                                       (2,0,0,b'sp_ny_manhattan',False),
                                       (2,1,1,b'sp_ny_manhattan',False),
                                       (2,1,0,b'sp_ny_manhattan2',False),
                                       (2,1,0,b'sp_ny_manhattan',True)]:
        g.put(state,route)
        g.put(state+8,1)
        g.put(ui+40,slot)
        g.put(0xa98aac,online)
        g.cpu.mem_write(g.model+0x100,level+b'\0')
        g.call(g.target(0x515fbc))
        assert g.word(state+4)==int(pair) and g.word(state+8)==0
        if not online:assert g.word(0x9310f0)==1+int(pair)
        if not route or pair:
            loc=g.call(0x549a76)
            assert bytes(g.cpu.mem_read(loc,4))==(b'coop' if pair else b'save')
    print("PASS: campaign admission, solo, network, unsupported maps and isolated save path")
    npc=host+624*28
    # Exercise the real lookup and both paths at the caller's stack depth.
    # A poisoned stack must never determine which bones will be hidden.
    for playing,entity in ((0,host),(0,guest),(1,npc),(1,host),(1,guest)):
        g.put(state+4,playing)
        g.cpu.mem_write(g.stack+0x54,b'\xa5'*32)
        assert g.call(g.target(0x5bbed0),entity)==0
        mask=bytes(24) if playing and entity!=npc else b'\xa5'*24
        assert bytes(g.cpu.mem_read(g.stack+0x54,32))==b'\xa5'*4+mask+b'\xa5'*4
    print("PASS: first campaign body visibility mask for both players, bounded and isolated")
    for pc in (0x45bb20,0x5bbea0,0x47ef00,0x423c90,0x46e650,0x5267a0,0x52b6b0,0x57e5b0,0x48d3a0):
        g.cpu.mem_write(pc,b'\xc3')
    for i,entity in enumerate((host,guest,npc)):
        sent=g.model+0x200+i*0x60
        g.put(entity+0x114,sent)
        g.put(sent,entity)
        g.put(sent+4,2)
        g.put(entity+0x150,100)
        g.put(entity+0xb0,1)
    actor=g.model+0x800
    for adr,v in ((host+0x10c,ps),(guest+0x10c,qs),(qs+0x104,1),(ps+0x108,169),
               (ps+0x330,36),(ps+0x234,36),(npc,13),(npc+0x110,actor),(npc+0x25c,3),
               (npc+0xec,0x42c80000),(actor+0xd4,4),(0x196fb00,g.model+0x1000),
               (0x13c0220+12,g.model+0x700),(g.model+0x700,g.model+0x500),
               (0x1e06980,guest),(0x1e02b0c,4),(g.arena+0x8190,6)):
        g.put(adr,v)
    g.cpu.mem_write(g.model+0x500,b'body_rangers_bdu_assault_a\0')
    for idx,part in ((4,b'weapon_m4_sp_iw5'),(5,b'head_tank_b')):
        g.put(0x13c0220+4*idx,g.model+0x700+4*idx)
        g.put(g.model+0x700+4*idx,g.model+0x500+32*idx)
        g.cpu.mem_write(g.model+0x500+32*idx,part+b'\0')
    g.put(npc+0x1e0,4 | 5<<16)
    g.put(npc+0x21e,32 | 1<<16)
    g.put(npc+0x134,2)
    g.cpu.mem_write(g.model+0x1044,b'Pvt. Test\0')
    traces=[]
    def floor(cpu,pc,size,user):
        esp=cpu.reg_read(UC_X86_REG_ESP)
        result,start,end,bounds,skip,mask=struct.unpack('<6I',cpu.mem_read(esp+4,24))
        assert (bounds,skip,mask)==(0x870f60,1,0x2810011)
        x,y,z=struct.unpack('<3f',cpu.mem_read(start,12))
        dest=struct.unpack('<3f',cpu.mem_read(end,12))[2]
        traces.append((x,y,z))
        if not allow or (x==100 and y==0 and dest<z):
            cpu.mem_write(result+41,b'\1')
        else:
            fraction=(z+2)/(z-dest) if dest<z else 1.
            cpu.mem_write(result,struct.pack('<4f',fraction,0,0,1))
            g.put(result+32,1022)
    g.cpu.mem_write(0x484370,b'\xc3')
    g.cpu.hook_add(UC_HOOK_CODE,floor,begin=0x484370,end=0x484370)
    allow=False
    g.call(g.target(0x52efa0),guest)
    assert g.word(state+32)==5 and not g.word(state+24) and not g.word(qs+0x330)
    assert not g.word(guest+0x25c) and not g.word(state+12)
    allow=True
    traces.clear()
    for linked,visible in ((True,0),(False,1),(True,0),(False,1)):
        g.put(host+0x1d4,int(linked))
        g.call(g.target(0x52efa0),guest)
        assert g.word(state+8)==visible,(g.word(state+8),g.word(state+32),g.word(state+28))
        name=g.call(g.target(0x55f8a9),1)
        if linked:
            assert not g.word(name)
            g.call(0x405d1a)
            assert not g.word(g.arena+0x14e5c+0x1070)
        else:
            assert bytes(g.cpu.mem_read(name,10))==b'Pvt. Test\0'
            assert g.word(state+12)==npc and g.word(qs+0x330)==36
            assert g.word(guest+0x25c)==3
            assert g.word(guest+0x1e0)==5 and g.word(guest+0x21e)&0xffff==1
            assert g.word(guest+0x134)==1 and g.word(npc+0x1e0)==4 | 5<<16
    assert traces[0]==(100.,0.,28.) and len(traces)==4
    landing=struct.unpack('<3f',g.cpu.mem_read(qs+28,12))
    assert landing[:2]==(68.,-32.) and abs(landing[2]+1)<1e-4
    print("PASS: campaign checks ground, standing clearance and path once before transfer")
    # Inventory transitions, AI retirement and reuse of the same slot
    # must not trigger another handoff or interrupt the split picture.
    g.put(qs+0x1c,0x43200000)
    g.put(qs+0x330,87)
    for k in (0x330,0x108):
        g.put(ps+k,0)
        g.call(g.target(0x52efa0),guest)
        assert g.word(state+8) and g.word(state+12)==npc
    g.put(npc+0xb0,0)
    g.call(g.target(0x52efa0),guest)
    assert not g.word(state+12) and not g.word(state+16) and g.word(state+8)
    g.put(npc+0xb0,1)
    g.put(npc+0xec,0x43480000)
    g.put(ps+0x108,169)
    g.put(ps+0x330,36)
    g.cpu.mem_write(g.model+0x1044,b'Other\0')
    for restart in (False,True):
        if restart:
            g.call(g.target(0x515fbc))
            assert not g.word(state+8) and not g.word(state+24)
        for movie in (0,1,0):
            g.put(ps+4,movie)
            g.call(g.target(0x52efa0),guest)
            assert g.word(state+8)==1-movie and not g.word(state+12)
            assert g.word(qs+0x1c)==0x43200000 and g.word(qs+0x330)==87
            assert g.word(npc+0xec)==0x43480000
            assert bytes(g.cpu.mem_read(state+68,10))==b'Pvt. Test\0'
    print("PASS: campaign fixed soldier, continuous play and checkpoint without respawn")
    print("PASS: campaign head/tag retained without duplicate gear or recycled actor")
    print("PASS: mission actor name, handoff, guest input suppression and cinematic return")
    model,obj,bind,pose,parents,mask=[g.model+i*0x1000 for i in range(2,8)]
    g.put(0x13c0220+12,model)
    g.put(model+4,0x106)
    g.put(model+0x28,parents)
    g.put(parents+4,4)
    g.put(model+0x38,bind)
    g.put(obj+0x78,pose)
    g.put(host+0x25c,3)
    g.cpu.mem_write(0x630b50,b'\xc3')
    g.cpu.mem_write(bind+32,struct.pack('<4f',-.5,-.5,-.5,.5))
    spine=pose+5*32
    original=struct.pack('<4f',0,0,0,1)
    for seat,pitch in enumerate((30.,-30.)):
        ctrl=0xa862c0+72*seat
        g.put(0x9ac010+0x194*seat+0x34,ctrl)
        g.cpu.mem_write(ctrl,struct.pack('<6f',pitch*.4,0,0,pitch*.6,0,0))
        g.put(obj+4,(seat+1)<<16)
        g.put(mask,0x4000000)
        g.cpu.mem_write(spine,original)
        hook=g.target((0x47bfb9,0x4bdac4)[seat])
        g.call(hook,model,obj+20,1,mask,0,0)
        corrected=bytes(g.cpu.mem_read(spine,16))
        x,y,z,w=struct.unpack('<4f',corrected)
        assert abs(x*x+y*y+z*z+w*w-1)<1e-5 and abs(y-x-pitch/30*.258819)<1e-5
        g.put(mask,0)
        g.call(hook,model,obj+20,1,mask,0,0)
        assert g.cpu.mem_read(spine,16)==corrected
        g.put(mask,0x4000000)
        g.put(obj+4,3<<16)
        g.call(hook,model,obj+20,1,mask,0,0)
        assert g.cpu.mem_read(spine,16)==corrected
    print("PASS: independent campaign spine pitch, normalized rotations, cached bones and NPC guard")


def mock_local_files(g, files):
    """In-memory Win32 files for the staged PE, including atomic replacement."""
    def name(a):
        return bytes(g.cpu.mem_read(a,150)).split(b'\0')[0]
    opened={}
    def create(p,access,*args):
        path=name(p)
        if access==0x40000000: files[path]=b''
        if path not in files: return 0xffffffff
        opened[321]=[path,0]
        return 321
    def read(h,p,n,count,_):
        path,offset=opened[h]
        data=files[path][offset:offset+n]
        if data: g.cpu.mem_write(p,data)
        opened[h][1]+=len(data)
        g.put(count,len(data))
        return 1
    def write(h,p,n,count,_):
        files[opened[h][0]]=bytes(g.cpu.mem_read(p,n))
        g.put(count,n)
        return 1
    def replace(src,dst,flags):
        assert flags==9
        files[name(dst)]=files.pop(name(src))
        return 1
    def register(iat,addr,n,callback):
        if iat: g.put(iat,addr)
        def api(cpu,addr_,size,user):
            sp=cpu.reg_read(UC_X86_REG_ESP)
            result=callback(*(g.word(sp+4+4*i) for i in range(n)))
            cpu.reg_write(UC_X86_REG_EAX,result)
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+4+4*n)
        g.cpu.hook_add(UC_HOOK_CODE,api,begin=addr,end=addr)
    base=g.model+0x9000
    for i,(iat,n,func) in enumerate((
            (0,3,replace),(0x7e21d0,7,create),(0x7e21c0,0,lambda:2),
            (0x7e2308,5,read),(0x7e2228,5,write),(0x7e21f4,1,lambda h:1),
            (0x7e20a8,1,lambda h:1),(0x7e211c,1,lambda p:1),
            (0x7e228c,2,lambda mod,sym:base),(0x7e2120,2,lambda p,b:1))):
        register(iat,base+16*i,n,func)

def test_pad_options(path):
    from build_input_test import MENU_DATA_OFFSET
    g=Game(path)
    ui=0x1c00458
    base=g.arena+MENU_DATA_OFFSET+ARMORY_OFFSET+0x207400
    sticks=br'players2\mw3ss_profiles\sticks.cfg'
    files={sticks:bytes([10,3])}
    mock_local_files(g,files)
    hook=g.model+0x4000
    g.put(base,hook)
    prefs=15
    def dispatch(cpu,addr,size,user):
        nonlocal prefs
        sp=cpu.reg_read(UC_X86_REG_ESP)
        op,option=g.word(sp+4),g.word(sp+8)
        assert op in (4,5)
        if op==5: prefs^=option
        cpu.reg_write(UC_X86_REG_EAX,prefs)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+4)
    g.cpu.hook_add(UC_HOOK_CODE,dispatch,begin=hook,end=hook)
    entry=0x4d01c5+struct.unpack("<i",g.cpu.mem_read(0x4d01c1,4))[0]
    prepare=g.target(entry+12)
    def device(model,caps):
        g.put(base+4+116*4,int(bool(model)))
        g.put(base+4+16,20)
        g.put(base+4+20,model)
        g.put(base+4+36,caps)
    def z(a):
        return bytes(g.cpu.mem_read(a,72)).split(b'\0')[0].decode('cp1252')
    for j,original in enumerate((48,41)):
        menu=g.model+0x1000*j
        g.put(menu,menu+0x100)
        g.put(menu+4,menu+0x200)
        g.cpu.mem_write(menu+0x200,b'pc_options_controls'+(b'_ingame' if j else b'')+b'\0')
        g.put(menu+0xa8,original)
        g.put(menu+0xac,menu+0x300)
        prototype=menu+0x500
        g.put(menu+0x300+4*(original-11),prototype)
        g.put(prototype,menu+0x700)
        g.put(prototype+0xb8,1)
        g.cpu.mem_write(menu+0x700,b'movement\0')
        g.put(ui+0xa38,127)
        def rows():
            g.call(prepare,ui,menu)
            count=g.word(menu+0xa8)
            return [g.word(g.word(menu+0xac)+4*i) for i in range(original,count)]
        def labels():
            return [z(g.word(row+0xe4)) for row in rows()]
        device(0,0)
        assert labels()==['Vibration     Yes','P1 sensitivity   < 10 / 10 >','P2 sensitivity   < 3 / 10 >']
        device(5,3|4|8|16)
        assert len(rows())==4 and labels()[3]=='Light bar     Yes'
        device(8,63)
        assert len(rows())==4
        device(7,512|63|64)
        assert len(rows())==8 and not any('Bluetooth' in s for s in labels())
        device(8,512|63|1024)
        assert len(rows())==10 and labels()[5]=='Haptic feedback     Yes'
        assert g.word(ui+0xa38)==137
        for k,row in enumerate(rows()):
            i=[0,8,9,1,2,3,4,5,6,7][k]
            cb=g.word(ui+0x38+4*(127+i))
            trigger=g.word(row+0x100)
            text=z(g.word(g.word(g.word(trigger+4))))
            assert z(g.word(cb+4))==z(g.word(row)) and '"'+z(g.word(cb+4))+'"' in text
            assert abs(struct.unpack('<f',g.cpu.mem_read(row+8,4))[0]-153.334-k*20)<.001
            old=prefs
            g.call(prepare,ui,cb)
            if i>=8:
                assert files[sticks]==bytes([1,3] if i==8 else [10,4])
                assert prefs==old
                for _ in range(9): g.call(prepare,ui,cb)
                assert files[sticks]==bytes([10,3])
                continue
            assert prefs==old^(1<<i)
            assert labels()[k].endswith('No' if old&(1<<i) else 'Yes')
            g.call(prepare,ui,cb)
            assert prefs==old
        device(0,0)
        assert len(rows())==3
        g.call(prepare,ui,g.word(ui+0x38+4*129))
        assert prefs==15
    print("PASS: native Controls and pause, all toggles, hardware filtering and hot-unplug")

def test_pair_routing(path):
    """Exercise both orders on the compiled adapter, including identical product IDs."""
    from build_input_test import MENU_DATA_OFFSET
    for host,guest in ((1,2),(2,1),(6,7),(7,6),(1,6),(6,1),(4,9),(9,4)):
        g=GuestKeyboard(path)
        base=g.arena+MENU_DATA_OFFSET
        state=g.source
        desktop=base+ARMORY_OFFSET+0x207200
        bridge=base+ARMORY_OFFSET+0x207400
        xbox,sony=state+0x8100,state+0x8110
        online={host,guest}
        samples={}
        def bit(slot):
            return 1<<(slot-(1 if slot<5 else 2))
        def packet(slot):
            buttons,forward=samples.get(slot,(0,0))
            return struct.pack('<IHBBhhhh',1,buttons,0,0,0,forward,0,0)
        def driver(cpu,addr,size,user):
            sp=cpu.reg_read(UC_X86_REG_ESP)
            a,b,c=(g.word(sp+k) for k in (4,8,12))
            if addr==xbox:
                status=0 if a+1 in online else 1167
                if not status: cpu.mem_write(b,packet(a+1))
            elif a==1:
                status=0
                cpu.mem_write(c,bytes(116*4))
                for slot in online:
                    if slot<6: continue
                    status|=1<<(slot-6)
                    cpu.mem_write(c+116*(slot-6),packet(slot)+struct.pack('<IIII',100+slot,7,0x054c,0x0ce6))
            else:
                status=1
            cpu.reg_write(UC_X86_REG_EAX,status)
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+(12 if addr==xbox else 4))
        for cb in (xbox,sony):g.cpu.hook_add(UC_HOOK_CODE,driver,begin=cb,end=cb)
        g.put(state,xbox)
        g.put(bridge,sony)
        g.put(state+116,sum(bit(s) for s in online if s<5))
        def menu(flags,p2=0):
            g.put(state+164,0)
            return g.call(g.entry,0,0,0,state,p2,16,0xa0000002|flags,0)
        menu(0)
        samples[host]=(0x4000,0)
        menu(0)
        assert g.word(state+56)==host
        g.put(desktop+8,host)
        samples[host]=samples[guest]=(0x1000,0)
        assert (menu(1025)>>8)&255==bit(guest)
        samples.clear()
        menu(1025,guest)
        g.put(base+40,guest)
        def move(p2,active=True):
            cmd=g.command+int(p2)*0x100
            g.cpu.mem_write(cmd,bytes(64))
            g.put(cmd,123)
            flags=4 if p2 else 0x80000008 if active else 0x80000000
            g.call(g.entry,cmd,cmd+64,cmd+80,state,guest,16,flags,0)
            return struct.unpack('<b',g.cpu.mem_read(cmd+28,1))[0]
        samples[guest]=(0,-32768)
        g.put(state+56,0)
        assert move(False,False)==0, "P2 reached P1 during level loading"
        assert move(False)==0 and g.word(state+56)==host
        samples[host]=(0,32767)
        assert (move(True),move(False))==(-127,127)
        assert (g.word(state+188),g.word(state+192))==(guest,host)
        online.remove(host)
        assert (move(False),move(True))==(0,-127)
        online.add(host)
        if host<5:g.put(state+116,g.word(state+116)|bit(host))
        assert (move(True),move(False))==(-127,127)
        online.remove(guest)
        assert (move(True),move(False))==(0,127)
    print("PASS: 8 controller pairs, lobby ownership, loading, opposite sticks, unplug and reconnect")

def test_native_pad_bridge(path):
    from build_input_test import MENU_DATA_OFFSET
    g=GuestKeyboard(path)
    hook=g.source+0x1910
    state=g.arena+MENU_DATA_OFFSET+ARMORY_OFFSET+0x207400
    ps,ent=0x138ce0c,0x1197d48
    stick=0
    for address,value in ((state,hook),(0x9310f0,2),(0x1e02b0c,4),(ent+0x10c,ps),
                          (ps+0x104,1),(ent+0x150,100),(ps+0x330,25),(ps+0x3cc,25),(ps+0x3d0,16)):
        g.put(address,value)
    mask=3
    writes=[]
    def io(cpu,address,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        op,port,ptr=(g.word(sp+i) for i in (4,8,12))
        if op==1:
            assert port==0x50530001
            cpu.mem_write(ptr,bytes(116*4))
            for i in range(2):
                if mask & (1<<i):
                    cpu.mem_write(ptr+i*116,struct.pack('<IHBBhhhhIIII',3,0x40 if i else 0,0,0,
                        0,32767 if i else 0,stick,stick,41+i,8 if i else (5 if mask==1 else 1),0x054c,0x0df2 if i else (0x09cc if mask==1 else 2)))
        else:
            assert op==2 and port==(0 if mask==1 else 1)
            writes.append(struct.unpack('<IIII',cpu.mem_read(ptr,16)))
        cpu.reg_write(UC_X86_REG_EAX,mask if op==1 else 1)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+4)
    g.cpu.hook_add(UC_HOOK_CODE,io,begin=hook,end=hook)
    def frame(now,flags=0):
        g.cpu.mem_write(g.command,bytes(64))
        g.put(g.command,now)
        g.put(g.command+0x14,25)
        g.put(ps,now)
        g.call(g.entry,g.command,g.view,g.view+16,g.source,7,16,flags,ps+0x234)
    frame(100)
    assert g.word(g.source+88)==3 and (g.word(g.source+128),g.word(g.source+132))==(2,0x0df2)
    assert g.word(g.command+4)==0x2002 and g.cpu.mem_read(g.command+28,1)==b'\x7f'
    assert writes[-1]==(42,2,0,100<<16)
    g.put(ps+0x3d0,15)
    frame(116)
    assert writes[-1][:2]==(42,2) and writes[-1][2] and writes[-1][3]&65535
    frame(132,2)
    assert writes[-1]==(42,0,0,0)
    mask=2
    frame(148)
    assert g.word(g.source+88)==2 and g.word(g.source+132)==0x0df2
    mask=0
    frame(164)
    assert not g.word(g.source+88) and not g.word(g.command+4)
    print("PASS: native PS2/Edge slots, J2 input and effects without XInput, pause, unplug")

    # Actual solo Resistance state with a wired DS4v2, no server-side J2.
    mask=1
    ps,ent=0x1381d48,0x1197ad8
    for addr,val in ((0x9310f0,1),(0x1dfec94,4),(0x1e02b0c,0),(g.arena+0x8008,6),
                     (g.source+56,6),(ent+0x10c,ps),(ps+0x104,0),(ent+0x150,100),
                     (ps+0x330,25),(ps+0x3cc,25),(ps+0x3d0,16)):
        g.put(addr,val)
    frame(180,0x80000000)
    assert writes[-1]==(41,1,0,100<<16),writes
    g.put(ps+0x3d0,15)
    frame(196,0x80000000)
    assert writes[-1][2] and writes[-1][3]&65535
    g.put(ent+0x150,30)
    frame(212,0x80000000)
    assert writes[-1][3]>>24 and (writes[-1][3]>>16)&255==30
    frame(228,0x80000002)
    assert writes[-1]==(41,0,0,0)
    print("PASS: solo DS4v2 with inactive guest slot, rumble, lightbar health and pause")
    sensitivity=g.arena+MENU_DATA_OFFSET+ARMORY_OFFSET+0x216000
    stick=24000
    def sweep(seat,flags,start):
        for j,(first,second) in enumerate(((5,5),(1,10),(10,1),(0,0))):
            g.put(sensitivity,first)
            g.put(sensitivity+4,second)
            g.cpu.mem_write(g.view,bytes(32))
            frame(start+j*16,flags)
            angles=struct.unpack('<2f',g.cpu.mem_read(g.view,8))
            if j==0:
                normal=angles
                assert all(abs(v)>.01 for v in normal),angles
            scale={0:1.,1:.40,5:1.,10:1.75}[(first,second)[seat]]
            assert all(abs(v-baseline*scale)<.0001 for v,baseline in zip(angles,normal)),(seat,j,angles,normal)
    sweep(0,0x80000000,244)
    mask=3
    ps,ent=0x138ce0c,0x1197d48
    g.put(0x9310f0,2)
    g.put(0x1e02b0c,4)
    sweep(1,0,324)
    print("PASS: separate J1/J2 stick sensitivity at levels 1, 5, 10 and default on both axes")

def test_guest_cycle(path):
    from build_input_test import MENU_DATA_OFFSET
    g=GuestKeyboard(path)
    base=g.arena+MENU_DATA_OFFSET
    pc=base+ARMORY_OFFSET+0x207200
    ps=0x138ce0c
    for a,v in ((0x9310f0,2),(0x1e02b0c,4),(g.arena+0x8190,6),(base+40,5),(pc+8,1),
                (ps+0x104,1),(ps+0x330,25),(0x9945bc,42)):
        g.put(a,v)
    for i,item in enumerate((25,3,0x10038,18)):
        g.put(ps+0x234+i*4,item)
        g.put(0x1d39e70+4*(item&255),g.model+0x100*i)
        g.put(g.model+0x100*i+0x38,int(item==3))
    notes=[]
    def notify(cpu,address,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        notes.append((g.word(sp+4),g.word(sp+8)))
    g.cpu.mem_write(0x4af140,b'\xc3')
    g.cpu.hook_add(UC_HOOK_CODE,notify,begin=0x4af140,end=0x4af140)
    def step(expected,wheel=None):
        if wheel is not None:
            g.call(g.target(0x438eb9 if wheel else 0x438ed5),0,wheel)
        g.cpu.mem_write(g.command,bytes(64))
        g.put(g.command+20,g.call(0x4d4a70,ps))
        g.call(g.entry,g.command,g.view,g.view+16,g.source,5,16,4,ps+0x234)
        assert g.word(g.command+20)==expected,(g.word(g.command+20),expected)
        assert g.word(0x9945bc)==42 and not g.word(pc+20)
    step(18,0)
    step(25,1)  # reverse on the very next frame without a release frame
    step(25)
    step(0x10038,1)
    g.put(ps+0x330,0x10038)
    step(0x10038)
    assert not notes and not g.word(g.source+40)
    g.put(ps+0x334,2)
    g.put(ps+0x324,3)
    step(3,1)
    g.put(ps+0x334,0)
    step(18)
    g.put(ps+0x330,18)
    step(18)
    g.put(pc+8,0)
    for expected in (25,0x10038):
        assert g.key(0x6d,0x4a,False,True) and g.key(0x6d,0x4a,False,False)
        step(expected)
    step(0x10038)
    assert notes==[(1,66),(1,66)],notes
    print("PASS: guest wheel both ways, immediate reversal, temporary slot, keypad taps and isolated host HUD")


def test_host_cycle(path):
    """Run the game's selector, input queue, command packer and HUD lookup together."""
    g=GuestKeyboard(path)
    ps,cgps=0x1381d48,0x984b88
    pad,port=g.source,g.source+0x1900
    queue=g.arena+0x9000
    selected=0x9945bc
    guest=g.guest_field(selected)
    # Two primary slots separated by non-primary slots. The second slot has
    # extra variant bits, so comparing or copying only the base ID is wrong.
    first,second=25,0x10038
    for i,item in enumerate((first,3,72,second)):
        for base in (ps,cgps):
            g.put(base+0x234+i*4,item)
        definition=g.model+0x1000*i
        g.put(0x1d39e70+4*(item&255),definition)
        g.put(definition+0x38,int(item in (3,72)))
    for a,v in ((0x9310f0,2),(0x1dfec94,4),(0x1e02b0c,4),(0x96f0b8,g.model+0x9000),
                (0x1d3a420,72),(0x984b78,2345),(selected,second),(ps+0x330,second),
                (cgps+0x330,second),(queue+0x28,second),(0x994cc0,3),(queue+0x2c,3),
                (pad,port),(pad+56,1),(pad+116,1),(guest,31),(queue+0xbe5c+0x28,31)):
        g.put(a,v)
    button=0
    def poll(cpu,address,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        assert g.word(sp+4)==0
        cpu.mem_write(g.word(sp+8),struct.pack('<IHBBhhhh',1,button,0,0,0,0,0,0))
        cpu.reg_write(UC_X86_REG_EAX,0)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+12)
    g.cpu.hook_add(UC_HOOK_CODE,poll,begin=port,end=port)
    g.cpu.mem_write(0x4af140,b'\xc3')  # Script notification tested separately.
    def cycle(down,expected,solo=False):
        nonlocal button
        button=0x8000 if down else 0
        g.cpu.mem_write(g.command,bytes(64))
        g.cpu.reg_write(UC_X86_REG_EAX,0)
        g.cpu.reg_write(UC_X86_REG_ESI,g.command)
        g.call(0x57de60)
        g.call(g.entry,g.command,g.view,g.view+16,pad,5 if not solo else 0,16,
               0x80000000 if solo else 0x80000008,ps+0x234)
        g.cpu.reg_write(UC_X86_REG_ESI,0x96f098)
        hud=g.call(0x566e50)
        actual=(g.word(g.command+0x14),g.word(selected),g.word(queue+0x28),hud)
        assert actual==(expected,)*4,(actual,expected)
        if not solo:
            # The magazine warning uses the equipped model until the new
            # animation has actually committed, never the pending HUD slot.
            g.cpu.reg_write(UC_X86_REG_ESI,0x96f098)
            assert g.call(g.target(0x4e89b4))==g.word(cgps+0x330)
        assert g.word(queue+0x2c)==3 and not g.word(pad+76)
        assert g.word(guest)==31 and g.word(queue+0xbe5c+0x28)==31
    cycle(True,first)
    assert g.word(0x9945c4)==2345
    for i in range(140):
        if i==14:
            g.put(ps+0x330,first)
            g.put(cgps+0x330,first)
        cycle(i<45,first)
    cycle(True,second)
    cycle(False,second)
    cycle(True,first)  # a second tap during the transition
    cycle(False,first)
    g.put(0x9310f0,1)
    g.put(0x1e02b0c,0)
    cycle(True,second,True)
    cycle(False,second,True)
    g.put(0x96f0b8,0)
    cycle(True,second,True)  # no snapshot during level transition
    print("PASS: host pad, native selector, HUD and next command agree through hold, rapid reversal, solo and map transition")


def test_gamepad_feedback(path):
    g=GuestKeyboard(path)
    ps=0x138ce0c
    ent=0x1197d48
    pad=g.source
    actuators=g.arena+0x3d400+MENU_OWNER_OFFSET+0xa0
    read,write=pad+0x1900,pad+0x1910
    for address,value in ((pad,read),(pad+116,2),(actuators,write),(0x9310f0,2),
                         (0x1e02b0c,4),(ent+0x10c,ps),(ps+0x104,1),(ps+0x330,25),
                         (ps+0x3cc,25),(ps+0x3d0,16),(ent+0x150,100)):
        g.put(address,value)
    calls=[]
    buttons=0x40
    def io(cpu,address,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        port,out=g.word(sp+4),g.word(sp+8)
        assert port==1
        if address==read:
            cpu.mem_write(out,struct.pack('<IHBBhhhh',1,buttons,0,0,0,32767,0,0))
        else:
            calls.append((port,g.word(out)))
        cpu.reg_write(UC_X86_REG_EAX,0)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+12)
    for address in (read,write):
        g.cpu.hook_add(UC_HOOK_CODE,io,begin=address,end=address)
    g.cpu.mem_write(pad+0x810,b'\xa1'+struct.pack('<I',pad+0x1908)+b'\xc3')
    def frame(now,flags=0):
        g.put(pad+0x1908,now)
        g.put(pad+180,now)
        g.put(pad+112,now)
        g.cpu.mem_write(g.command,bytes(64))
        g.put(g.command,now)
        g.put(g.command+0x14,g.word(ps+0x330))
        g.put(ps,now)
        g.call(g.entry,g.command,g.view,g.view+16,pad,2,16,flags,ps+0x234)
    frame(100)
    assert g.word(g.command+4)==0x2002 and g.cpu.mem_read(g.command+28,1)==b'\x7f'
    # Confirm both bits against the actual game's +breath_sprint dispatch.
    from unicorn.x86_const import UC_X86_REG_EDI
    g.cpu.reg_write(UC_X86_REG_ESP,g.stack)
    g.put(g.stack+0x14,1)
    g.cpu.reg_write(UC_X86_REG_ESI,1)
    g.cpu.reg_write(UC_X86_REG_EBX,9)
    g.run(0x438746,0x43884f)
    g.put(g.command+4,0)
    g.cpu.reg_write(UC_X86_REG_ECX,1)
    g.cpu.reg_write(UC_X86_REG_ESI,g.command)
    g.run(0x57dc90,0x57dd7a)
    g.cpu.reg_write(UC_X86_REG_ESI,g.arena+0x230)
    g.cpu.reg_write(UC_X86_REG_EDI,g.command)
    g.run(0x57d5e1,0x57d604)
    assert g.word(g.command+4)==0x2002
    print("PASS: left stick click equals both native +breath_sprint bits with forward input")
    assert not calls
    buttons=0
    g.put(ps+0x3d0,15)
    frame(110)
    assert calls[-1][1]>>16 and len(calls)==1
    frame(130)
    assert len(calls)==1
    frame(180)
    assert calls[-1]==(1,0)
    g.put(ps+0x3d0,16)
    frame(190)
    assert len(calls)==2
    g.put(ent+0x150,65)
    frame(210)
    assert calls[-1][1]&65535
    frame(230,2)
    assert calls[-1]==(1,0)
    frame(240)
    g.put(ent+0x150,40)
    frame(250)
    assert calls[-1][1]
    g.put(pad+184,0)
    frame(260)
    assert calls[-1]==(1,0)
    g.put(pad+184,1)
    frame(270)
    g.put(ps+0x3d0,15)
    frame(280)
    assert calls[-1][1]
    g.put(pad+116,0)
    frame(290)
    assert calls[-1]==(1,0)
    print("PASS: XInput port isolation, shot and damage pulses, reload, timeout, pause, focus and unplug")
    g.put(pad+116,2)
    notifications=[]
    def notify(cpu,address,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        notifications.append((g.word(sp+4),g.word(sp+8)))
    g.cpu.mem_write(0x4af140,b'\xc3')
    g.cpu.hook_add(UC_HOOK_CODE,notify,begin=0x4af140,end=0x4af140)
    frame(300)
    buttons=0x8000
    frame(320)
    frame(340)
    assert notifications==[(1,66)],notifications
    print("PASS: native teammate call with one slot, one notification per physical press")
    buttons=0
    ps,ent=0x1381d48,0x1197ad8
    for addr,val in ((0x9310f0,1),(0x1dfec94,4),(0x1e02b0c,0),(ent+0x10c,ps),(ps+0x104,0),(ent+0x150,100),(ps+0x330,25),
                     (ps+0x3cc,25),(ps+0x3d0,16),(pad+56,2)):
        g.put(addr,val)
    # Controller is idle during incoming damage. The last menu device
    # indicator is cleared independently of the actual host controller.
    def host(now):
        g.put(pad+0x1908,now)
        g.put(pad+180,now)
        g.put(pad+112,now)
        g.put(ps,now)
        g.cpu.mem_write(g.command,bytes(64))
        g.put(g.command,now)
        g.put(actuators+0x48,0)
        g.call(g.entry,g.command,g.view,g.view+16,pad,0,16,0x80000000,ps+0x234)
    host(360)
    g.put(ent+0x150,55)
    host(380)
    assert calls[-1][1] and g.word(actuators+4)==2 and not g.word(actuators+36),calls
    host(650)
    assert calls[-1]==(1,0)
    buttons=1
    host(670)
    host(690)
    assert notifications==[(1,66),(0,80)],notifications
    buttons=0
    g.put(0x1e02b0c,4)
    print("PASS: split to solo, live host rumble survives cleared UI prompt, guest released")
    ps,ent=0x138ce0c,0x1197d48
    g.put(0x9310f0,2)
    g.put(pad+56,0)
    g.put(pad+116,2)
    frame(310)
    for i,item in enumerate((25,3,72,56)):
        g.put(ps+0x234+4*i,item)
        definition=g.model+0x300+128*i
        g.put(0x1d39e70+4*item,definition)
        g.put(definition+0x38,int(item in (3,72)))
    def select(now,pressed,expected):
        nonlocal buttons
        buttons=0x8000 if pressed else 0
        frame(now)
        assert g.word(g.command+0x14)==expected,(now,g.word(g.command+0x14))
    for t in range(320,960,16):
        select(t,t<400,56)
    g.put(ps+0x330,56)
    select(960,False,56)
    assert not g.word(pad+40) and not g.word(pad+36)
    select(976,True,25)
    g.put(ps+0x330,25)
    select(992,True,25)
    select(1008,False,25)
    select(1024,True,56)
    g.put(ps+0x240,0)
    select(1040,False,25)
    select(1056,True,25)
    assert not g.word(pad+40) and not g.word(pad+36)
    print("PASS: guest Y holds across 640 ms, acknowledges both ways, ignores offhands and cancels dropped slots")
    buttons=0
    g.put(ps+0x354,25)
    g.put(ps+0x358,60)
    definition=g.word(0x1d39e70+4*25)
    g.put(definition+0x238,15)
    g.put(definition+0x258,60)
    frame(1100)
    g.put(ps+0x3d0,14)
    frame(1120)
    soft=calls[-1][1]
    frame(1155)
    assert 0<calls[-1][1]<soft
    frame(1170)
    assert calls[-1]==(1,0)
    g.put(ps+0x3d0,16)
    g.put(ps+0x358,58)
    frame(1190)
    latch=calls[-1][1]
    frame(1250)
    assert latch and calls[-1]==(1,0)
    frame(1290)
    assert 0<calls[-1][1]<latch
    frame(1350)
    assert calls[-1]==(1,0)
    g.put(definition+0x238,95)
    g.put(definition+0x258,550)
    g.put(ps+0x3d0,15)
    frame(1900) # discontinuity must only seed a fresh sample
    assert calls[-1]==(1,0)
    g.put(ps+0x3d0,14)
    frame(1920)
    strong=calls[-1][1]
    assert strong>soft and (strong&65535)>(soft&65535)>0
    frame(1980)
    assert 0<calls[-1][1]<strong
    g.put(ent+0x150,4)
    frame(1985)
    assert (calls[-1][1]&65535)>30000
    frame(1990,2)
    assert calls[-1]==(1,0)
    print("PASS: adaptive dual motors, decay, confirmed reload phases, impact mix and time discontinuity")


def test_mixed_font_width(path):
    """Measure on the native IW5 paths with two distinguishable glyph pages."""
    from build_input_test import MENU_DATA_OFFSET
    g = Game(path)
    cpu = g.cpu
    base = g.arena + MENU_DATA_OFFSET + ARMORY_OFFSET
    state, atlas = base+0x217000, base+0x430000
    text, pack, font = g.source, g.source+512, g.model
    cpu.mem_write(state+1, b"\1")
    cpu.mem_write(state+18, b"\2")
    g.put(state+36+2*4, pack)
    g.put(pack+12, 16)
    g.put(atlas, g.model+4096)
    g.put(atlas+8, 1)
    for face, advance, offset in ((font, 5, 8192), (atlas+176, 9, 16384)):
        g.put(face+4, 32)
        g.put(face+8, 97)
        g.put(face+20, font+offset)
        for i in range(97):
            cpu.mem_write(font+offset+24*i+4, bytes([advance]))
    # Native ASCII uses 5 units, mixed text 9. The colored speaker uses
    # the stock material. Only the first line includes its width.
    for value, expected in ((b"AB", 10), (b"A\x81\x80B", 27),
                            (b"^2Sam: ^7A\x81\x80", 25+18),
                            (b"^2Sam: ^7A\x81\x80\nAAAAAA", 54)):
        cpu.mem_write(text, value+b"\0")
        for site in (0x444691, 0x429dea):
            width = g.call(g.target(site), text, 0x7fffffff, font, 0)
            assert width == expected, (value, width, expected)
    print("PASS: mixed font line measurement and native speaker on both width paths")


def test_menu_bounds(path):
    """Run all three IW5 hit paths, including IW5's real placement math."""
    g = Game(path)
    cpu = g.cpu
    item, name, menu = g.model, g.model+512, g.model+768
    g.put(item, name)
    g.put(item+0xb8, 1)
    g.put(item+0xec, menu)
    g.put(menu+4, name+64)
    placement = 0xb4dc90
    cpu.mem_write(0x47a4b0, b"\xb8"+struct.pack("<I", placement)+b"\xc3")

    def scalar(n):
        return struct.unpack("<I", struct.pack("<f", n))[0]

    def hit(pc, rect, y):
        cpu.mem_write(item+4, rect)
        cpu.reg_write(UC_X86_REG_ESI, item+4)
        cpu.reg_write(UC_X86_REG_EAX, 0)
        result = g.call(g.target(pc), scalar(100), scalar(y))
        assert cpu.reg_read(UC_X86_REG_ESI) == item+4
        assert cpu.mem_read(item+4, 20) == rect
        return bool(result)

    for w, h in ((1920, 1200), (1920, 1080), (1024, 768), (3440, 1440), (1919, 539), (1919, 540)):
        scale = min(w/640, h/480)
        cpu.mem_write(placement, struct.pack("<6f", scale, scale, w/640, h/480, 1/scale, 1/scale))
        cpu.mem_write(placement+32, struct.pack("<ff", w, h))
        for pc in (0x623ad8, 0x4e028d, 0x624757):
            for panel, row, step, offset in (
                    ("main_campaign", "CAMPAIGN_BUTTON_LIST_SPLIT", 20, 4/3),
                    ("main_specops", "SPECOPS_BUTTON_LIST_SPLIT", 20, 4/3),
                    ("pc_options_video", "OPTIONS_LIST_6", 20, 4/3),
                    ("pc_options_video_ingame", "mw3_language_link", 20, 4/3),
                    ("mw3_languages", "mw3_language_voice", 20, 0),
                    ("mw3_so_survival_setup", "SPECOPS_BUTTON_LIST_0", 20, 0),
                    ("mw3_so_modes", "card", 88, 0)):
                cpu.mem_write(name, row.encode()+b"\0")
                cpu.mem_write(name+64, panel.encode()+b"\0")
                for y, expected in ((110-.5/scale, 0), (110, 1), (110+.5/scale, 1), (110+step/2, 1)):
                    matches = []
                    for i in range(2):
                        rect = struct.pack("<4fI", 50, 110+offset+(i-1)*step, 200, step, 0x404)
                        if hit(pc, rect, y):
                            matches.append(i)
                    assert matches == [expected], (hex(pc), w, h, panel, y, matches)
    print("PASS: campaign, Spec Ops, settings and split rows agree on hover, press and click")


def test_visible_focus(path):
    """Exercise hit, focus and paint at the reported 1920x1200 coordinates."""
    g = Game(path)
    c = g.cpu
    placement = 0xb4dc90
    c.mem_write(placement, struct.pack("<6f", 2.5, 2.5, 3, 2.5, .4, .4))
    c.mem_write(placement+32, struct.pack("<ff", 1920, 1200))
    c.mem_write(placement+56, struct.pack("<ff", 144, 90))
    menu, items, name = g.model, g.model+256, g.model+512
    hit, caption, deco = g.model+1024, g.model+1536, g.model+2048
    g.put(menu+4, name)
    g.put(menu+0xa8, 4)
    g.put(menu+0xac, items)
    g.put(items, hit)
    g.put(hit, name+64)
    g.put(hit+0xb8, 1)
    g.put(hit+0xec, menu)
    g.put(deco+0xec, menu)
    c.mem_write(0x623c60, b"\xc3")  # Stop just as IW5 receives the evaluated window.

    def probe(pc, x, y, height):
        c.reg_write(UC_X86_REG_ESI, hit+4)
        c.reg_write(UC_X86_REG_EAX, 0)
        args = struct.unpack("<II", struct.pack("<ff", x/3, y*480/height))
        return bool(g.call(g.target(pc), *args))

    for panel, row, gap in ((b"main_campaign", b"CAMPAIGN_BUTTON_LIST_4", 1),
                            (b"main_specops", b"SPECOPS_BUTTON_LIST_4", 3),
                            (b"pc_options_video", b"OPTIONS_LIST_5", 1),
                            (b"mw3_languages", b"mw3_language_link", 1)):
        c.mem_write(name, panel+b"\0")
        c.mem_write(name+64, row+b"\0")
        g.put(items+4, 0)
        g.put(items+gap*4, caption)
        for slot in (5, 2, 7):
            top = 33.334+slot*20
            y0 = 90 + (top+(2/3 if panel==b"main_campaign" else 0))*2.5
            c.mem_write(caption+4, struct.pack("<4fI", -64, top, 276.667, 19.567, 0x101))
            for delta in (0, 4/3):
                c.mem_write(hit+4, struct.pack("<4fI", -68, top+delta, 305.333, 20, 0x101))
                for pc in (0x623ad8, 0x4e028d, 0x624757):
                    assert not probe(pc, 681, y0-1, 1200)
                    assert probe(pc, 681, 433 if slot==5 else y0+10, 1200)
                    assert probe(pc, 681, y0+49, 1200)
                    assert not probe(pc, 681, y0+51, 1200)
                for x, w, h, pad in ((-88, 325.33, 17.33, 4/3), (-88, 325.33, 8.67, 56/3),
                                     (213, 21.33, 16.5, 4/3)):
                    for flags in (5, 6):  # hover alone cannot take keyboard focus
                        g.put(hit+0x48, flags)
                        c.mem_write(deco+4, struct.pack("<4fI", x, top-20+pad, w, h, 0x101))
                        c.reg_write(UC_X86_REG_ESI, deco)
                        g.call(g.target(0x6259c8))
                        actual, = struct.unpack("<f", c.mem_read(deco+8, 4))
                        expected=top+pad-(20 if flags==5 else 0)
                        if panel==b"main_campaign" and flags==6:
                            expected+=2/3  # native Campaign highlight expression
                        assert abs(actual-expected) < .002
    print("PASS: 681,433 and keyboard/pad focus agree with the native bar, shadow and prompt")

    # Drive the native focus transition, including the menu cursor write at
    # 442BD0. The decoration starts on the old scripted row on every step.
    ctx, data, old, old_caption = g.source, menu+2560, menu+3072, menu+3584
    c.mem_write(name, b"main_campaign\0")
    c.mem_write(name+64, b"CAMPAIGN_BUTTON_LIST_5\0")
    c.mem_write(name+128, b"CAMPAIGN_BUTTON_LIST_4\0")
    g.put(menu, data)
    g.put(menu+0x4c, 6)
    c.mem_write(items, struct.pack("<4I", old, old_caption, hit, caption))
    for item, label, text, slot in ((old, old_caption, name+128, 4), (hit, caption, name+64, 5)):
        y = 33.334+20*slot
        g.put(item, text)
        g.put(item+0xec, menu)
        g.put(item+0xb8, 1)
        g.put(item+0x48, 6 if item==old else 4)
        c.mem_write(item+4, struct.pack("<4fI", -68, y+4/3, 305.333, 20, 0x101))
        c.mem_write(label+4, struct.pack("<4fI", -64, y, 276.667, 19.567, 0x101))
    assert probe(0x623ad8, 681, 433, 1200)
    for active, previous, index, mouse_y in ((hit,old,2,433), (old,hit,0,400), (hit,old,2,450)):
        c.reg_write(UC_X86_REG_EBX, ctx)
        c.reg_write(UC_X86_REG_EDI, active)
        args = struct.unpack("<II", struct.pack("<ff", 681/3, mouse_y/2.5))
        assert g.call(0x620ec0, *args, 2)==1
        assert g.word(data+0x68)==index
        assert g.word(active+0x48)&2 and not g.word(previous+0x48)&2
        c.mem_write(deco+4, struct.pack("<4fI", -88, 134.667 if not index else 114.667, 325.33, 17.33, 0x101))
        c.reg_write(UC_X86_REG_ESI, deco)
        g.call(g.target(0x6259c8))
        assert abs(struct.unpack("<f", c.mem_read(deco+8,4))[0]-(115.334+10*index)) < .002
    print("PASS: native focus changes between Options and Credits update the cursor and highlight together")

    # The shop uses centred units but IW5's cursor uses full-viewport units.
    # Between draw passes a full-screen placement puts this point on Back.
    g.put(0x9310f0, 2)
    g.put(g.arena+0x8000+0x190, 6)
    g.put(0x1e02b0c, 4)
    owner = g.arena+0x3d400+MENU_OWNER_OFFSET
    bound = g.arena+0x3d400+ARMORY_OFFSET+4
    c.mem_write(name, b"survival_armory_test\0")
    g.put(owner, 0)
    c.mem_write(hit+4, struct.pack("<4fI", 91, 121, 79, 20, 0x202))
    assert probe(0x623ad8, 1217, 459, 600)  # Reproduce the wrong full-screen hit.
    c.mem_write(hit+4, struct.pack("<4fI", -175, 76, 350, 22, 0x202))
    assert not probe(0x623ad8, 1217, 459, 600)
    for height in (1200, 1079):
        c.mem_write(placement+32, struct.pack("<ff", 1920, height))
        for mask, seat in ((1, 0), (3, 1), (3, 0), (2, 1)):
            g.put(owner, mask)
            g.put(bound, seat)
            rows = height//2 if not seat else height-height//2
            for pc in (0x623ad8, 0x4e028d, 0x624757):
                for rect, expected in (((-175, 76, 350, 22), True), ((91, 121, 79, 20), False)):
                    c.mem_write(hit+4, struct.pack("<4fI", *rect, 0x202))
                    assert probe(pc, 1217 if height==1200 else 1180, 459*rows/600, rows)==expected
                assert g.call(0x47a4b0, 0)==placement
    g.put(owner, 0)
    assert g.call(g.target(0x61a2f0), 0)==placement
    print("PASS: 1217,459 reaches the list, not Back, between draw passes and with two separate stores")


def test_campaign_pointer(path):
    """Run physical input through focus, Window_Paint, cursor draw and menu action."""
    g = Game(path)
    c = g.cpu
    ctx, menu, data, names = 0x1c00458, g.model, g.model+512, g.model+1024
    items, bar, first = menu+256, menu+12000, menu+2048
    primary, full = 0xb4dc90, 0xb4dd70
    c.mem_write(names, b"main_campaign\0")
    for offset, value in ((0x38,menu),(0xa38,1),(0xa3c,menu),(0xa7c,1)):
        g.put(ctx+offset, value)
    for offset, value in ((0,data),(4,names),(0x4c,6),(0xac,items),(0xa8,16)):
        g.put(menu+offset, value)
    c.mem_write(menu+8, struct.pack("<4fI", 0,0,640,480,0))
    g.put(data, 1)
    g.put(g.arena+0x8000, 16)
    g.put(0x1c00438, g.source)
    g.put(0x21cd678, g.source)
    for row in range(8):
        item = first + 1024*row
        label = item+512
        top = 33.334+row*20
        name = names+64*(row+1)
        suffix = "SPLIT" if row==2 else str(row-int(row>2))
        c.mem_write(name, ("CAMPAIGN_BUTTON_LIST_"+suffix+"\0").encode())
        g.put(item, name)
        g.put(item+0xb8, 1)
        g.put(label+0xe4, names)
        g.put(label+0x44, 0x100000)
        for j, node in enumerate((item,label)):
            g.put(items+row*8+j*4, node)
            g.put(node+0xec, menu)
            g.put(node+0x48, 0x10004)
        # The hit expression may still be from an earlier layout pass.
        c.mem_write(item+4, struct.pack("<4fI", -68,top,305.333,20,0x101))
        c.mem_write(label+4, struct.pack("<4fI", -64,top,276.667,19.567,0x101))
    c.mem_write(bar+4, struct.pack("<4fI", -88,34.667,325.333,17.333,0x101))
    g.put(bar+0xec, menu)
    g.put(bar+0x30, 3)
    g.put(bar+0xa0, 1234)
    g.put(bar+0x48, 0x10004)
    # Stub the clock, OS mouse capture, GPU submission and action execution.
    c.mem_write(0x4a1610, b"\xb8\xe8\x03\0\0\xc3")
    for address in (0x5530d0,0x423b10,0x61def0):
        c.mem_write(address,b"\xc3")
    draws, actions = [], []
    def capture(cpu, pc, *_):
        if pc==0x61def0:
            actions.append(cpu.reg_read(UC_X86_REG_EAX))
        else:
            sp = cpu.reg_read(UC_X86_REG_ESP)
            draws.append(struct.unpack("<4f", cpu.mem_read(sp+4,16)))
    for address in (0x423b10,0x61def0):
        c.hook_add(UC_HOOK_CODE,capture,begin=address,end=address)

    def paint(slot):
        c.reg_write(UC_X86_REG_ESI,bar)
        g.call(g.target(0x6259c8),ctx,bar,slot,0x3f800000,0x3f800000,0,0,0,0)
        return draws[-1]

    def check(x,y,row):
        g.call(g.target(0x62e7eb),x,y,0,0)
        expected = first+row*1024
        assert g.word(data+0x68)==2*row, (w,h,x,y,row,g.word(data+0x68))
        assert g.word(expected+0x48)&6==6
        _,by,_,bh = paint(slot)
        assert abs(by+bh/2-(safe+(44+20*row)*scale))<.02
        c.reg_write(UC_X86_REG_ESP,g.stack)
        g.put(g.stack+12,0)
        g.run(0x478657,0x4786df)
        left,top,cw,ch = draws[-1]
        assert abs(left+cw*30.5/64-x)<.01 and abs(top+ch*30.5/64-y)<.01
        actions.clear()
        g.call(g.target(0x4d98db),ctx,menu,0xc8,1)
        assert actions==[expected], (w,h,x,y,row,actions)

    for w,h in ((1920,1200),(1024,768),(1280,1024),(1280,720),(1366,768),
                (1919,1079),(2560,1080),(3440,1440),(5120,1440),(3840,2160),(900,1600)):
        scale = min(w/640,h/480)
        safe = h*.075
        for slot in (primary,full):
            g.put(0xb4dc88, 2 if slot==full else 0)
            for p in (primary,full):
                # In the second pass input retains a different safe area.
                y0 = h*.10 if slot==full and p==primary else safe
                c.mem_write(p,struct.pack("<6f",scale,scale,w/640,h/480,1/scale,1/scale))
                c.mem_write(p+32,struct.pack("<2f",w,h))
                c.mem_write(p+56,struct.pack("<4f",w*.075,y0,w*.925,h-y0))
            paint(slot)
            x = round(w*.075+198*scale)
            for row in range(8):
                edge = round(safe+(34.0005+row*20)*scale)
                if row:
                    check(x,edge-1,row-1)
                check(x,edge,row)
                check(x,round(safe+(44+row*20)*scale),row)
            if (w,h)==(1920,1200):
                check(637,285,2)
                check(681,433,5)
                check(637,250,1)
                # Cursor arrived before the button could take focus. Normal
                # press must re-evaluate it even after the 200 ms hover gate.
                c.mem_write(ctx+0x10,struct.pack("<ff",637/3,285/2.5))
                g.put(ctx+0x18,400)
                actions.clear()
                g.call(g.target(0x4d98db),ctx,menu,0xc8,1)
                assert actions==[first+2048]
                assert g.word(data+0x68)==4
                # Focus changes by keyboard/controller must survive repeated
                # samples from a stationary mouse and accept Enter.
                c.reg_write(UC_X86_REG_EBX,ctx)
                c.reg_write(UC_X86_REG_EDI,first+3072)
                assert g.call(0x620ec0,0,0,0)==1
                g.call(g.target(0x62e7eb),637,285,0,0)
                assert g.word(data+0x68)==6
                actions.clear()
                g.call(g.target(0x4d98db),ctx,menu,13,1)
                assert actions==[first+3072], actions
    print("PASS: Campaign pointer tip, focus, bar and action at 11 resolutions and both placements")


def test_languages_page(path):
    """Run the menu installer and event dispatch on stock-shaped menu fixtures."""
    from build_input_test import MENU_DATA_OFFSET

    for playing, available in ((False, 7), (True, 5)):
        g = Game(path)
        cpu = g.cpu
        ctx = 0x1c00458
        dispatch = g.target(0x4d98db)
        prepare = g.target(dispatch-0x370+12)
        base = g.arena+MENU_DATA_OFFSET+ARMORY_OFFSET
        state = base+0x217000
        cpu.mem_write(state, bytes([1, 1, 1, 0, 0, 0, 0, 0, available]))
        cpu.mem_write(state+21, bytes([available, 0, available]))
        g.put(base+0x216000+44, 1)
        g.put(base+0x216000+48, 1)
        bar, title, tabs = (6, 29, 6) if playing else (10, 36, 7)
        suffix = "_ingame" if playing else ""

        def put_string(ptr, text):
            cpu.mem_write(ptr, text.encode()+b"\0")
            return ptr

        def fixture(page, group):
            items = page+512
            g.put(page, page+192)
            g.put(page+4, put_string(page+440, "pc_options_"+group+suffix))
            g.put(page+192+0x68, title+1)
            g.put(page+0xac, items)
            g.put(page+0xa8, title+7)
            for i in range(title+7):
                item = page+1024+i*512
                g.put(items+i*4, item)
                g.put(item+0xec, page)
                name, x, y, width = "", 253.5, 100, 344
                if bar+2 <= i < bar+2+2*tabs:
                    j = i-bar-2
                    if j%2 == 0:
                        name, x, y, width = "OPTIONS_LIST_"+str(j//2), -68, 34+2/3+j*10, 305+1/3
                    else:
                        x, y, width = -64, 33+1/3+(j-1)*10, 276+2/3
                if i == title:
                    g.put(item+0xe4, put_string(item+460, "@MENU_CONTROLS"))
                elif i == title+1:
                    name, y = "movement", 33+1/3
                if name:
                    g.put(item, put_string(item+400, name))
                    g.put(item+0xb8, 1)
                cpu.mem_write(item+0x18, struct.pack("<4fI", x, y, width, 20, 0x101))
            return page

        def listing(page):
            return [g.word(g.word(page+0xac)+4*i) for i in range(g.word(page+0xa8))]

        controls = fixture(g.source, "controls")
        video = fixture(g.model, "video")
        g.put(ctx+0x38, controls)
        g.put(ctx+0x3c, video)
        g.put(ctx+0xa38, 2)
        for panel in (video, controls):
            g.call(prepare, ctx, panel)
            items = listing(panel)
            g.call(prepare, ctx, panel)
            assert items == listing(panel)
            assert len(items) == title+9+(2 if panel == controls else 0)
            assert g.word(panel+192+0x68) == title+3
            hit, caption = items[title+1:title+3]
            assert g.word(hit+0xb8) == 1 and g.word(caption+0xb8) == 0
            for item, anchor in ((hit, bar+2), (caption, bar+3)):
                a, b = [struct.unpack("<4fI", cpu.mem_read(addr+0x18, 20))
                        for addr in (item, items[anchor])]
                assert a[0] == b[0] and abs(a[1]-b[1]-20*tabs) < .001 and a[2:] == b[2:]
        page = g.word(ctx+0x40)
        g.call(prepare, ctx, page)
        active = listing(page)[g.word(g.word(page)+0x68)]
        assert g.word(active+0x48) & 2 and g.word(active+0xb8) == 1
        g.put(active+0x48, 0x10004)
        rows = [i for i in listing(page) if g.word(i+0xb8) and g.word(i+0xe4)]
        assert len(rows) == available.bit_count()
        cpu.mem_write(0x4dfd30, b"\xb8\x55\x00\x00\x00\xc3")
        for j, channel in enumerate(c for c in (1, 4, 2) if available & c):
            item = rows[j]
            g.put(item+0x48, 0x10006)
            assert g.call(dispatch, ctx, page, 0x9d, 1) == item
            assert cpu.mem_read(state+16+channel, 1) == b"\2"
            assert g.call(dispatch, ctx, page, 0x9d, 0) == 0x55
            assert g.call(dispatch, ctx, page, 0x9c, 1) == item
            assert cpu.mem_read(state+16+channel, 1) == b"\0"
            for key in (0x9a, 0x9b, 27, 0xc8):
                assert g.call(dispatch, ctx, page, key, 1) == 0x55
            g.call(dispatch, ctx, page, 13, 1)
            assert cpu.mem_read(state+16+channel, 1) == b"\2"
            g.put(item+0x48, 0x10004)
        assert g.call(dispatch, ctx, video, 0x9d, 1) == 0x55
        g.put(rows[-1]+0x48, 0x10007)
        g.call(prepare, ctx, page)
        assert [i for i in listing(page) if g.word(i+0x48) & 3] == [active]
        personal = base+0x216000
        for j, item in enumerate(listing(controls)[-2:]):
            g.put(item+0x48, 0x10006)
            g.put(personal+j*4, 5)
            assert g.call(dispatch, ctx, controls, 0x9d, 1) == item
            assert g.word(personal+j*4) == 6
            assert g.word(controls+192+0x68) == len(listing(controls))-2+j
            assert g.call(dispatch, ctx, controls, 0x9c, 1) == item
            assert g.word(personal+j*4) == 5
            g.put(item+0x48, 0x10004)
    print("PASS: Languages tab, stock cursor, compressed rows, independent channels and native fallback")


def test_text_fit(path):
    """The three native item painters share the same frame and click target."""
    g = Game(path)
    cpu = g.cpu
    item, name, text, rect, font = (g.model+i for i in (0, 512, 640, 768, 832))
    g.put(item, name)
    cpu.mem_write(name, b"language_value\0")
    cpu.mem_write(text, b"Translation\0")
    g.put(font+4, 48)
    cpu.mem_write(0x444680, b"\xb8"+struct.pack("<I", 300)+b"\xc3")
    for site, painter in ((0x61f25e, 0x54c240), (0x61f303, 0x434480), (0x61f35d, 0x47b220)):
        cpu.mem_write(painter, b"\xc3")
        for width, expected in ((128, 124/300), (256, .45), (76, 72/300)):
            original = struct.pack("<ffffI", 40, 60, width, 20, 0)
            cpu.mem_write(rect, original)
            cpu.reg_write(UC_X86_REG_ESI, item)
            g.call(g.target(site), 0, text, rect, font, 100, 200, 0x3f000000, 0, 0, 8, 0, 0)
            scale = struct.unpack("<f", cpu.mem_read(g.stack+28, 4))[0]
            assert abs(scale-expected) < 1e-6, (hex(site), scale, expected)
            assert g.word(g.stack+20) == 100 and g.word(g.stack+24) == 200
            assert cpu.mem_read(rect, len(original)) == original
        for sy in (1.125, 1.5, 2.25, 2.5, 3.0):
            placement = g.model+1024
            cpu.mem_write(placement, struct.pack("<ff", sy, sy))
            for width in (128, 256):
                cpu.mem_write(rect, struct.pack("<ffffI", 40, 60, width, 20, 0))
                cpu.reg_write(UC_X86_REG_ESI, item)
                g.call(g.target(site), placement, text, rect, font, 100, 200, 0x3f000000, 0, 0, 8, 0, 0)
                scale = struct.unpack("<f", cpu.mem_read(g.stack+28, 4))[0]
                px = 48*sy*scale
                assert abs(px-round(px)) < .0001 and scale*300 <= width-4+.001
    print("PASS: all three localized painters preserve native bounds, anchors and whole-pixel em sizes")


def test_language_channels(path):
    """Execute both audio lookups and the translation call sites in the release PE."""
    from build_input_test import MENU_DATA_OFFSET
    from index_languages import serialize

    g = Game(path)
    cpu = g.cpu
    state = g.arena + MENU_DATA_OFFSET + ARMORY_OFFSET + 0x217000

    def destination(pc):
        assert cpu.mem_read(pc, 1) == b"\xe8"
        return pc + 5 + struct.unpack("<i", cpu.mem_read(pc + 1, 4))[0]

    original = 0
    def stock(cpu, address, size, user):
        esp = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EAX, original if address == 0x539500 else g.model)
        cpu.reg_write(UC_X86_REG_EIP, g.word(esp))
        cpu.reg_write(UC_X86_REG_ESP, esp + 4)

    for address in (0x539500, 0x4ff000):
        cpu.hook_add(UC_HOOK_CODE, stock, begin=address, end=address)
    for site in (0x627f8b, 0x628090):
        for original, choice, expected in ((0, 1, 4), (4, 0, 0)):
            cpu.mem_write(state+20, bytes([choice]))
            for name, voice in ((b"sound/voiceovers/dialogue.wav", True),
                                (b"SOUND\\BATTLECHATTER\\line.wav", True),
                                (b"sound/music/theme.wav", False),
                                (b"sound/voiceovers_backup/file.wav", False)):
                cpu.mem_write(g.stack+0x18, name+b"\0")
                for active in (0, 3, 4, 7):
                    g.put(state+12, active)
                    actual = g.call(destination(site))
                    assert actual == (expected if voice and active & 4 else original)
    print("PASS: both native voice lookups, EN and ES routing, music and disabled-channel fallback")

    # Synthetic translations exercise the exact key/source comparison independently of media.
    for site in (0x46df93, 0x53a8a4, 0x549229, 0x61355f):
        for channel, key in ((1, b"MENU_TEST"), (2, b"SUBTITLE_TEST"), (2, b"VIDSUBTITLES_TEST")):
            data = serialize("english", "spanish", 3, [0]*16, {(key,b"Test"):b"Prueba"})
            pack, pointers = g.source, g.source+512
            cpu.mem_write(pack, data)
            g.put(state+36+4, pack)
            g.put(state+92+4, pointers)
            g.put(pointers, pack+data.index(b"Prueba"))
            g.put(g.model, g.model+32)
            g.put(g.model+4, g.model+64)
            cpu.mem_write(g.model+64, key+b"\0")
            for active, text in ((channel, b"Test"), (3-channel, b"Test"), (channel, b"Different")):
                cpu.mem_write(state+17, bytes([active == 1, active == 2]))
                cpu.mem_write(g.model+32, text+b"\0")
                g.put(state+12, active)
                found = g.call(destination(site), 27, g.model+64, 0)
                assert found == (pointers if active == channel and text == b"Test" else g.model), (hex(site),channel,key,active,text,hex(found),hex(pointers),hex(g.model))
    print("PASS: independent menu and caption lookups reject mismatched source text")

    # Native captions also run through the typographic rules. Simulate one
    # allocated page to test engine-owned entry pointers without Win32 calls.
    cpu.mem_write(state+1, b"\x01")
    g.put(state+12, 0)
    cache = g.arena + MENU_DATA_OFFSET + ARMORY_OFFSET + 0x431000
    g.put(cache+2048*4, g.source+0x4000)
    g.put(cache+2048*4+4, 0x4000)
    original_text = b"^2Sam: ^7 wait  ,i need help !\0"
    g.put(g.model, g.model+256)
    cpu.mem_write(g.model+256, original_text)
    for key in (b"SUBTITLE_TEST", b"VIDSUBTITLES_TEST", b"MENU_TEST"):
        cpu.mem_write(g.model+64, key+b"\0")
        def resolve():
            return g.call(destination(0x46df93), 27, g.model+64, 0)
        found = resolve()
        assert found == resolve()
        if key == b"MENU_TEST":
            assert found == g.model
        else:
            expected = b"^2Sam: ^7Wait, I need help!\0"
            assert cpu.mem_read(g.word(found), len(expected)) == expected
            assert cpu.mem_read(g.word(found+4), len(key)+1) == key+b"\0"
        assert cpu.mem_read(g.model+256, len(original_text)) == original_text
    print("PASS: persistent native and movie caption formatting, menu and source isolation")



def test_split_labels(path):
    g=Game(path)
    pad=g.arena+0x33000+560
    for addr,value in ((0x9310f0,2),(0x1e02b0c,4),(g.arena+0x8190,6),
                       (pad+16,1),(pad+188,1),(pad+116,1),(pad+184,1)):
        g.put(addr,value)
    g.cpu.mem_write(0x4d6da0,b'\xb8\x44\0\0\0\xc3')
    def lookup(action,seat):
        g.put(pad-560+176,seat)
        g.cpu.mem_write(g.source,action+b'\0')
        result=g.call(g.target(0x61f70c),0,g.source,g.model)
        if result==68:return b'keyboard'
        assert result==1
        return bytes(g.cpu.mem_read(g.model,40)).split(b'\0')[0]
    for name,label in [(b'+activate',b'[X]'),(b'+sprint',b'[LS]'),(b'+usereload',b'[X]'),
                       (b'+reload',b'[X]'),(b'weapnext',b'[Y]'),(b'skip',b'[D-PAD UP]')]:
        assert label in lookup(name,2),(name,lookup(name,2))
        assert lookup(name,1)==b'keyboard'
    g.put(pad+116,0)
    assert lookup(b'+activate',2)==b'keyboard'
    g.put(pad+116,1)
    g.put(pad+184,0)
    assert lookup(b'+activate',2)==b'keyboard'
    g.put(pad+184,1)
    g.put(0x9310f0,1)
    assert lookup(b'+activate',2)==b'keyboard'
    print("PASS: Xbox HUD bindings per camera, focus, disconnect and single-player fallback")
    # Slots 6 and 7 are independent WinMM instances. J1 uses DualSense,
    # J2 uses XInput and the native keyboard table remains available.
    from build_input_test import MENU_DATA_OFFSET
    base=g.arena+MENU_DATA_OFFSET
    for addr,value in ((0x9310f0,2),(pad+88,2),(pad+132,0x0ce6),(pad+116,0x21),
                       (pad+56,7),(pad+192,7),(base+MENU_OWNER_OFFSET+0xe8,7)):
        g.put(addr,value)
    for name,label in [(b'+activate',b'[SQUARE]'),(b'+sprint',b'[L3]'),(b'+usereload',b'[SQUARE]'),
                       (b'+gostand',b'[CROSS]'),(b'weapnext',b'[TRIANGLE]'),(b'skip',b'[D-PAD UP]'),
                       (b'+stance',b'[CIRCLE]'),(b'+actionslot 1',b'[CREATE]'),(b'pause',b'[OPTIONS]')]:
        assert lookup(name,1)==label,(name,lookup(name,1))
    assert b'[X]' in lookup(b'+activate',2)
    g.put(base+MENU_OWNER_OFFSET+0x20,1)
    assert lookup(b'+activate',2)==b'[SQUARE]'
    g.put(base+MENU_OWNER_OFFSET+0x20,0)
    g.put(base+ARMORY_OFFSET+4,1)
    assert b'[X]' in lookup(b'+activate',1)
    g.put(base+ARMORY_OFFSET+4,0)
    g.put(0x9310f0,1)
    g.put(0x1dfec94,4)
    g.put(0x1e02b0c,0)
    assert lookup(b'+activate',1)==b'[SQUARE]'
    g.put(pad+116,1)
    assert lookup(b'+activate',1)==b'keyboard'
    print("PASS: mixed DualSense and Xbox HUD, pause owner, shop owner, solo and unplug")
    g.put(0x9310f0,2)
    g.put(0x1e02b0c,4)
    g.put(g.source+0x104,1)
    g.cpu.mem_write(0x426910,b'\xc3')
    for current,previous,ammo in ((25,36,1),(25,36,16),(36,25,30),(25,36,16)):
        g.put(g.source+0x330,current)
        g.put(g.source+0x3cc,current)
        g.put(g.source+0x3d0,ammo)
        g.put(g.guest_field(0x9945bc),previous)
        assert g.op(0,g.source)
        assert g.word(g.guest_field(0x9945bc))==current
        assert g.word(g.guest_field(0x984b88+0x3d0))==ammo
        g.put(g.guest_field(0x9945bc),previous)
        g.cpu.reg_write(UC_X86_REG_ESI,g.guest)
        assert g.call(g.target(0x4e89b4))==current
    print("PASS: HUD follows equipped guest item and committed clip across reload and swap")


def test_guest_replay(path):
    """Replay with unsent commands from the previous round, then consume a fresh one."""
    from unicorn.x86_const import UC_X86_REG_EBX
    g = GuestKeyboard(path)
    host = g.arena + 0x9000
    guest = host + 0xBE5C
    pad = g.arena + 0x33000 + 560
    last, server_ps = 0x1E06940, 0x138CE0C
    g.put(0x1E06E80, g.model)
    g.put(g.model+12, g.model+32)
    g.cpu.mem_write(g.model+32, b"so_survival_mp_paris\0")
    g.cpu.mem_write(0x62ABE0, b"\xb8"+struct.pack("<I",g.model+64)+b"\xc3")
    for pc in (0x44D700,0x57E5B0,0x48D3A0,0x45BB20,0x5BBEA0):
        g.cpu.mem_write(pc,b"\xc3")
    rebuilt=[]
    def world_model(cpu,pc,size,user):
        rebuilt.append(g.word(cpu.reg_read(UC_X86_REG_ESP)+4))
    g.cpu.hook_add(UC_HOOK_CODE,world_model,begin=0x5BBEA0,end=0x5BBEA0)
    g.put(0x1197D48+0x25C,7)
    g.put(g.arena+0x8190,6)
    g.put(0x1E02B0C,4)
    g.put(0x1E06980,0x1197D48)
    g.put(0x1197BE4,0x1381D48)
    g.put(0x1197E54,server_ps)
    g.put(server_ps+0x104,1)
    g.put(server_ps+0x234,25)
    g.put(0x1D39E70+25*4,g.model+96)
    g.cpu.mem_write(pad,bytes(g.cpu.mem_read(g.source,240)))
    g.put(pad+184,0)
    g.put(host+0x70,123)
    for stale in (224359,256390):
        g.put(server_ps+0x330,0)
        g.put(guest+0x1070,65)
        g.put(guest+0x1074,62)
        for i in range(64):
            g.put(guest+0x70+64*i,stale)
        g.put(last,stale)
        g.put(pad+16,5)
        g.put(pad+36,41)
        g.put(pad+40,300)
        g.put(g.model+76,0)
        g.call(g.target(0x515FBC))
        assert g.word(0x9310F0)==1 and g.word(last)==stale and g.word(guest+0x1070)==65
        g.put(g.model+76,1)
        g.call(g.target(0x515FBC))
        assert g.word(0x9310F0)==2
        assert g.word(last)==0 and g.word(last+64)==0x1197D48
        assert not any(g.cpu.mem_read(guest+0x70,0x1008))
        assert g.word(host+0x70)==123 and g.word(pad+16)==5 and not g.word(pad+36)
        g.put(0x1E06E88,301)
        g.call(0x405D1A)
        assert g.word(guest+0x1070)==1
        g.cpu.reg_write(UC_X86_REG_EBX,1)
        g.cpu.reg_write(UC_X86_REG_ESP,g.stack)
        g.run(0x50A4B2,0x50A50D)
        assert g.word(guest+0x1074)==1
        assert g.word(last)==301 and g.word(last+20)==25
        # Simulate the server accepting the command. Reusing a model ID on
        # a new level still requires an attachment rebuild, exactly once.
        g.put(server_ps+0x330,g.word(last+20))
        rebuilt.clear()
        for _ in range(2):
            g.call(g.target(0x52EFA0),0x1197D48)
        assert rebuilt==[1],rebuilt
    print("PASS: two same-level replays, clean guest ring, fresh loadout, host and binding preserved")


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
    g = GuestKeyboard(path)
    tag = g.arena+0x3d400+MENU_OWNER_OFFSET
    g.put(tag,1)
    g.key(0x68,0x48,False,True)
    assert g.frame(ui=True)==(127,0), "P1's armory blocked P2 walking"
    g.put(tag,2)
    assert g.frame()==(0,0), "guest moved while shopping"
    g.key(0x68,0x48,False,False)
    g.cpu.mem_write(0x4d9850,b"\xc3")
    direct=[]
    def read_key(cpu,pc,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        direct.append((g.word(sp+8),g.word(sp+12)))
    g.cpu.hook_add(UC_HOOK_CODE,read_key,begin=0x4d9850,end=0x4d9850)
    def shop():
        g.put(g.source+164,0)
        g.call(g.entry,0,0,0,g.source,5,16,0xA000007a,0)
    shop()
    for key,scan,ext in ((0x28,0x50,True),(0x65,0x4c,False),(0x60,0x52,False)):
        g.key(key,scan,ext,True)
        shop()
        if key!=0x60:
            g.key(key,scan,ext,False)
            shop()
    assert direct==[(key,edge) for key in (0x9b,13,27) for edge in (1,0)],direct
    g.put(tag,0)
    g.frame()
    assert not g.word(g.command+4), "guest jumped or used a station on exit"
    g.key(0x60,0x52,False,False)
    g.frame()
    g.key(0x60,0x52,False,True)
    g.frame()
    assert g.word(g.command+4), "next key press was lost"
    print("PASS: local keyboard shop, walking in other half, navigation and held-key release")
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
        assert not g.word(state+236), "unfocused device activated prompts"
        menu(True)
        assert g.word(state+56)==6 and not events, (g.word(state+56),events)
        circle=False
        menu(True)
        assert g.word(state+236)==6<<16, "idle controller reported navigation"
        circle=True
        menu(True)
        assert g.word(state+236)==(6<<16)|0x2000, "guest pad leaked into host gesture"
        assert events==[(0x1b,1),(0x1b,0)]
        events.clear()
        g.put(state+56,1)
        def guest_menu():
            g.put(state+164,0)
            g.call(entry,0,0,0,state,6,16,0xA000001a,0)
        guest_menu()
        assert g.word(state+236)==(1<<16)|0x401, "Xbox trigger, stick gesture or owner mismatch"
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
        # An armory is attached to one view. It never consumes the other
        # player's input or passes guest buttons through P1's event queue.
        tag=g.arena+0x3d400+MENU_OWNER_OFFSET
        events.clear()
        active=True
        g.put(tag,1)
        assert command(1,6,2)[2]>100
        assert command(0,6,2)==(0,0,0)
        g.put(tag,2)
        assert command(0,6,2)[1]>100
        assert command(1,6,2)==(0,0,0)
        assert g.word(state+16)==6
        active=False
        direct=[]
        def ui_key(cpu,addr,size,user):
            sp=cpu.reg_read(UC_X86_REG_ESP)
            direct.append(tuple(g.word(sp+i) for i in (4,8,12)))
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+4)
        g.cpu.hook_add(UC_HOOK_CODE,ui_key,begin=0x4d9850,end=0x4d9850)
        for circle in (False,True,True,False):
            g.put(state+164,0)
            g.call(entry,0,0,0,state,6,16,0xA000007a,0)
        assert direct==[(0,27,1),(0,27,0)] and not events, (direct,events)
    print("PASS: armory input for either seat, dedicated guest navigation without global events")
    print("PASS: Xbox, DS3, DS4 and DualSense, seat reversal, unplug while holding Circle, focus and pause")


def test_guest_profile(path):
    g = Game(path)
    scope = g.arena + 0x33000 + 176
    owner = g.arena + 0x3d400 + MENU_OWNER_OFFSET
    host, guest = 0x17648b5, 0x1e04540
    g.put(0x9310f0, 2)
    g.put(g.arena + 0x8000 + 0x188 + 8, 6)
    g.put(0x1e02b0c, 4)
    g.put(0x17668b1, 1)
    g.put(0x1e0693d, 0x7f)
    for ptr, credits, xp, challenge in ((host, 1750, 174640, b"streak"), (guest, 148, 248, b"headshot")):
        g.put(ptr + 2713, credits)
        g.put(ptr + 2717, 0)
        g.put(ptr + 8, xp)
        g.cpu.mem_write(ptr + 2385, challenge + b"\0")

    def read(view, expected):
        g.put(scope, view)
        for site in (0x6147ea, 0x61491a):
            assert g.call(g.target(site), 0) == expected
        return g.word(expected + 2713)

    # The same nested statement is evaluated for both physical slot-zero
    # windows, including repeated draws in the same frame, in either order.
    expr, token, stack = g.model, g.model + 0x80, g.model + 0x100
    g.put(expr, 1)
    g.put(expr+4, token)
    g.put(token, 1)
    g.put(stack, stack+0x40)
    g.put(stack+8, 60)
    for frame, order in ((5, (1,2)), (6, (2,1))):
        g.put(0x1bf9570, frame)
        for view in order:
            amount = read(view, host if view == 1 else guest)
            g.put(token+8, amount)
            result = g.call(0x617d10, 0, expr, stack)
            assert result == expr+0x30+(view-1)*8
            assert g.word(result+4) == amount
        assert (g.word(expr+0x34), g.word(expr+0x3c)) == (1750, 148)

    g.put(owner, 2)
    assert read(0, guest) == 148
    # Host earnings must not restart the guest's previous +148 animation.
    table, key = g.source+0x2000, g.source+0x100
    g.cpu.mem_write(key, b"surHUD_credits_animate\0")
    def credit_time(view, now):
        g.put(scope, view)
        g.put(0x1bf9574, now)
        timer = g.call(g.target(0x613b83), table, key)
        return g.call(0x40b270, timer) if timer else None
    assert credit_time(2, 5010) == 5010
    assert credit_time(1, 5020) is None
    g.put(host+2713, 1850)
    assert credit_time(2, 9080) == 5010
    g.put(host+2713, 1750)
    g.put(guest+2713, 48)
    assert credit_time(2, 9100) == 9100
    assert credit_time(0, 9200) == 9100
    assert read(1, host) == 1750 and read(2, guest) == 48
    g.put(host+2713, 1000)
    assert read(0, guest) == 48 and read(1, host) == 1000
    g.cpu.mem_write(g.source, b"N  2713 64\0")
    g.call(g.target(0x4deb8c), 1, g.source)
    assert g.word(host+2713) == 1000 and g.word(host+8) == 174640
    assert g.word(guest+8) == 248
    assert bytes(g.cpu.mem_read(host+2385, 7)) == b"streak\0"
    assert bytes(g.cpu.mem_read(guest+2385, 9)) == b"headshot\0"
    g.put(0x1e0693d, 0)
    assert read(2, owner+0x100+20) == 0
    for seats, online in ((1,0), (2,1)):
        g.put(0x9310f0, seats)
        g.put(0xa98aac, online)
        assert read(2, host) == 1000
        assert g.call(g.target(0x64e6c3), 0, 1) == host-4
    print("PASS: independent balances, cached expressions, guest stats, XP, armory and solo")


def test_pause_profile(path):
    """Exercise pause ownership, the two stats lookups and the UI expression cache."""
    from build_input_test import MENU_DATA_OFFSET, RENDER_PROBE_DATA_OFFSET
    g=Game(path)
    base=g.arena+MENU_DATA_OFFSET
    seat=base+MENU_OWNER_OFFSET+0x20
    scope=g.arena+RENDER_PROBE_DATA_OFFSET+176
    pad=scope-176+560
    ui=0x1c00458
    entry=guest_input_entry(path,g)
    poll=0x4d01c5+struct.unpack("<i",g.cpu.mem_read(0x4d01c1,4))[0]+0x40
    host,guest=0x17648b5,0x1e04540
    for addr,value in ((0x9310f0,2),(0x1e02b0c,4),(0x1e0693d,127),(0x17668b1,1),
                       (host+8,200314),(guest+8,510),(g.arena+0x8190,6),
                       (g.arena+0x8000,16),(0x1ce2308,200),(pad+12,1),
                       (pad+96,1),(pad+112,200),(pad+180,200),(pad+184,1)):
        g.put(addr,value)
    root,sub=g.model,g.model+0x200
    for m,name in ((root,b"pausedmenu"),(sub,b"pc_options_video")):
        g.put(m+4,m+0x100)
        g.cpu.mem_write(m+0x100,name+b"\0")
        g.put(m+0x4c,6)
    def stack(*menus):
        g.put(ui+0xa7c,len(menus))
        for i,m in enumerate(menus): g.put(ui+0xa3c+i*4,m)
        g.call(poll,0,0)
    keys=[]
    g.cpu.mem_write(0x492e90,b"\xc3")
    def log(cpu,pc,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        keys.append((g.word(sp+12),g.word(sp+16)))
    g.cpu.hook_add(UC_HOOK_CODE,log,begin=0x492e90,end=0x492e90)
    def enter(param):
        return g.call(entry,13,param,0,pad,5,0,0xe0000000,0)
    expr=g.source+0x3000
    token=expr+0x80
    result=expr+0x100
    g.put(expr,1)
    g.put(expr+4,token)
    g.put(token,1)
    g.put(result,result+0x40)
    g.put(result+8,60)
    g.put(0x1bf9570,22)
    # Have the native UI painter query player data inside each real paint wrapper.
    seen=result+0x80
    g.cpu.mem_write(0x478540,b"\x6a\x00\xb8"+struct.pack("<I",g.target(0x6147ea))+
                    b"\xff\xd0\x83\xc4\x04\xa3"+struct.pack("<I",seen)+b"\xc3")
    def verify(profile):
        g.put(scope,0xffffffff)
        assert g.word(seat)==(2 if profile==guest else 1)
        for site in (0x6147ea,0x61491a):
            assert g.call(g.target(site),0)==profile
        g.put(token+8,g.word(profile+8))
        cached=g.call(0x617d10,0,expr,result)
        assert g.word(cached+4)==(510 if profile==guest else 200314)
        for view,own in ((1,host),(2,guest)):
            g.put(scope,view)
            g.put(seen,0)
            g.call(g.target(0x57f5ac if view==1 else 0x57f5b9),0)
            assert g.word(seen)==profile and not g.word(seat+4)
            assert g.call(g.target(0x6147ea),0)==own
    assert not enter(0x001c0001)
    assert enter(0x011c0001) and enter(0x411c0001)
    assert keys==[(27,1),(27,0)] and g.word(pad+216)==5
    stack(root)
    verify(guest)
    g.put(pad+216,0)  # Losing the requesting device cannot swap the bank.
    stack(root,sub)
    verify(guest)
    stack(sub)
    verify(guest)
    stack(root)
    verify(guest)
    stack()
    assert not g.word(seat)
    stack(root)
    verify(host)
    stack(root,sub)
    verify(host)
    stack()
    g.put(pad+216,6)
    g.put(pad+220,200)
    stack(root)
    verify(guest)
    stack()
    assert not g.word(pad+216)
    g.put(pad+216,6)
    g.put(pad+220,(200-1150)&0xffffffff)  # Stale even across clock wrap.
    stack(root)
    verify(host)
    g.put(0x9310f0,1)
    stack(root)
    assert not g.word(seat)
    print("PASS: pause requester, keypad Enter, controller, nested options, XP cache, resume and stale request")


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
    owner = g.arena+0x3d400+MENU_OWNER_OFFSET
    scope = g.arena+0x33000+176
    def verify_passes(tag):
        assert g.word(owner)==tag, (g.word(owner), tag)
        for view in (1,2):
            g.put(scope,view)
            expected = int(bool(tag & view))
            assert g.call(g.target(0x57f58e),0,0x10)==expected
            assert g.call(g.target(0x55fe7b),0,0x10)==expected
            assert g.call(g.target(0x41424e),0)==expected
        g.put(scope,0)
    seen=[]
    def cdecl(address, body):
        def hook(cpu,pc,size,user):
            sp=cpu.reg_read(UC_X86_REG_ESP)
            result=body(lambda n:g.word(sp+4*n))
            cpu.reg_write(UC_X86_REG_EAX,result or 0)
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+4)
        g.cpu.hook_add(UC_HOOK_CODE,hook,begin=address,end=address)
    panel=g.arena+0x3d400+ARMORY_OFFSET
    # Register a small native menu. Its transition block and one button
    # must get separate addresses even when both clients open the same name.
    g.put(ui+0xa38,1)
    g.put(ui+0x38,menu)
    g.put(menu,menu+0x200)
    g.put(menu+4,pool+16*4+4)
    g.put(menu+0xa8,1)
    g.put(menu+0xac,menu+0x300)
    g.put(menu+0x300,menu+0x400)
    g.put(menu+0x400+0xec,menu)
    def show(arg):
        assert arg(1)==0 and arg(3)==1
        assert bytes(g.cpu.mem_read(arg(2),len(title)))==title
        seen.append("open")
        g.put(conn,0x10)
        g.put(ui+0xa7c,1)
        current=g.word(ui+0x38)
        g.put(ui+0xa3c,current)
        g.put(current+0x4c,6)
        g.put(0x1c0ad14,9)
        if g.word(panel+4):
            assert current!=menu and g.word(current)!=g.word(menu)
            item=g.word(g.word(current+0xac))
            assert item!=menu+0x400 and g.word(item+0xec)==current
            g.put(item+0x4c,123)
            g.put(ui+0x10,543)
            g.put(ui+0xa80+8,77)
        return 1
    def close(arg):
        assert arg(1)==0
        seen.append("close")
        g.put(conn,0)
        g.put(ui+0xa7c,0)
    def nav(arg):
        if arg(7)&16:
            assert arg(7)&64 and g.word(panel+4) and g.word(ui+0xa3c)!=menu
            seen.append("guest controls")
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
    verify_passes(2)
    assert not g.word(conn)&0x10
    deliver(1,b"popupopen 2")
    assert seen.count("open")==1, "repeated snapshot reopened the shop"
    reply = g.source+0x1000
    g.cpu.mem_write(reply,b"cmd mr 2 back\n\0")
    host_queue=g.arena+0x1000
    guest_queue=host_queue+0x3618
    # Invoke the genuine menu-response adapter from the native guest paint
    # boundary, including the physical UI index zero.
    def paint(arg):
        assert arg(1)==0
        current=g.word(ui+0xa3c)
        if g.word(scope)==2:
            assert g.word(panel+4) and current!=menu
            assert g.word(ui+0x10)==543 and g.word(ui+0xa80+8)==77
            assert g.word(g.word(g.word(current+0xac))+0x4c)==123
        else:
            assert current==menu and not g.word(panel+4)
        seen.append("draw")
    cdecl(0x478540,paint)
    g.put(scope,2)
    g.call(g.target(0x57f5b9),0)
    assert seen[-1]=="draw" and not g.word(ui+0xa7c) and not g.word(conn)&16
    assert not g.word(ui+0x10) and not g.word(ui+0xa80+8)
    g.put(scope,0)
    # Host can open the same store after guest admission.
    g.call(g.target(0x56c1bd),0,pool+16*4+4,1)
    g.call(poll,0,124)
    verify_passes(3)
    g.put(ui+0x10,81)
    g.put(ui+0xa80+8,99)
    g.put(panel+0x207208,1)
    g.put(g.arena+0x3d400+40,5)
    events=[]
    def desktop_event(arg):
        events.append((g.word(panel+4),g.word(ui+0x10),g.word(conn)&16,arg(2)))
        return 1
    cdecl(0x47e700,desktop_event)
    cdecl(0x541020,desktop_event)
    assert g.call(g.target(0x57e493),0,16)==1
    assert g.call(g.target(0x62e7eb),10,20,3,-4 & 0xffffffff)==1
    g.call(g.target(0x54ba30),0,13,1,55)
    assert events==[(1,543,16,20),(1,543,16,13)]
    assert not g.word(panel+4) and g.word(ui+0x10)==81 and g.word(conn)&16
    g.put(owner,1)
    assert g.call(g.target(0x57e493),0,16)==0
    assert g.call(g.target(0x62e7eb),10,20,3,4)==1
    assert events[-1]==(0,81,0,20) and g.word(conn)&16
    g.put(owner,3)
    g.put(panel+0x207208,0)
    g.put(g.arena+0x3d400+40,0)
    print("PASS: PC guest mouse/key events, independent host store and restored physical catcher")
    for view in (2,1,2):
        g.put(scope,view)
        g.call(g.target(0x57f5ac),0)
        assert g.word(ui+0x10)==81 and g.word(ui+0xa80+8)==99
        assert g.word(ui+0xa3c)==menu and not g.word(menu+0x400+0x4c)
        assert g.word(conn)&16
    g.put(scope,0)
    # Exercise the native callback with the same scope bit observed in paint.
    g.put(panel+4,1)
    g.call(g.target(0x61cc28),0,reply)
    g.put(panel+4,0)
    assert g.word(host_queue+4)==0 and g.word(guest_queue+4)==1
    assert bytes(g.cpu.mem_read(guest_queue+12+64,10))==b"mr 2 back\0"
    cdecl(0x457c90,lambda arg:seen.append("host reply"))
    g.call(g.target(0x61cc28),0,reply)
    assert seen[-1]=="host reply" and g.word(guest_queue+4)==1
    deliver(2,b"popupclose")
    verify_passes(1)
    assert g.word(conn)&16 and g.word(ui+0xa3c)==menu
    # Reverse the order and release just the host.
    deliver(3,b"popupopen 2")
    verify_passes(3)
    g.call(g.target(0x56e5c0),0,1)
    verify_passes(2)
    assert not g.word(conn)&16 and not g.word(ui+0xa7c)
    # A passive host overlay cannot block or steal a private popup.
    g.put(ui+0xa3c,menu+0x100)
    g.put(ui+0xa7c,1)
    g.call(poll,0,125)
    verify_passes(2)
    deliver(4,b"popupclose")
    assert not g.word(owner) and g.word(ui+0xa7c)==1
    g.put(ui+0xa7c,0)
    g.call(g.target(0x56c1bd),0,pool+16*4+4,1)
    g.call(poll,0,126)
    verify_passes(1)
    assert g.word(conn)&0x10
    # With the top store open, the original slot-zero gates hide P2.
    g.put(scope,2)
    assert g.call(0x416150,0,0x10) and g.call(0x427050,0)
    assert not g.call(g.target(0x55fe7b),0,0x10)
    assert not g.call(g.target(0x41424e),0)
    g.put(scope,0)
    assert g.call(g.target(0x41424e),0)
    print("PASS: private shops only suppress HUD elements in their own view")
    print("PASS: concurrent native shops, private windows, cursor, locals, two reply routes, both close orders")
    # The host's pause screen uses the original game's full-screen UI.
    g.cpu.mem_write(pool+16*4+4,b"pause\0")
    g.call(poll,0,126)
    assert not g.word(owner)
    cdecl(0x416150,lambda arg:0x55)
    g.put(scope,1)
    assert g.call(g.target(0x57f58e),0,0x10)==0x55
    assert g.call(g.target(0x55fe7b),0,0x10)==0x55
    assert g.call(g.target(0x41424e),0)==1
    # A noninteractive guest notification must never open a host popup.
    g.put(ui+0xa7c, 0)
    g.put(conn, 0)
    g.put(scope, 0)
    g.put(0x1e0693d, 0x7f)
    g.cpu.mem_write(pool+16*8+4, b"surhud_display\0")
    g.cpu.mem_write(0xb342ba+2*(0xe9f+13), struct.pack("<H",8))
    timers = [(b"challenge", b"ch"), (b"armory", b"armory_unlock"),
              (b"unlock", b"unlock"), (b"performance", b"performance")]
    for seq, (event, _) in enumerate(timers, 5):
        g.put(0x1bf9574, 1000*seq)
        g.cpu.mem_write(0x1e04540+2288, event+b"\0")
        deliver(seq, b"openmenu 13")
        assert not g.word(owner) and not g.word(ui+0xa7c)
    g.put(scope, 2)
    for seq, (_, key) in enumerate(timers, 5):
        g.cpu.mem_write(reply, b"surHUD_"+key+b"_animate\0")
        timer = g.call(g.target(0x613b83), 0x1c00ed8, reply)
        assert timer and g.call(0x40b270, timer) == 1000*seq
    print("PASS: private guest notification timers and noninteractive display events")
    # The last stat fragment can trail the command. Replay once, including
    # for a guest without a writable progression record.
    g.put(scope,0)
    g.put(0x1e0693d,0x3f)
    g.put(0x1bf9574,9000)
    deliver(9,b"openmenu 13")
    g.cpu.mem_write(0x1e04540+2288,b"challenge\0")
    g.put(0x1e0693d,0x7f)
    for now in (9140,9300):
        g.put(0x1bf9574,now)
        g.call(poll,0,123)
    g.put(scope,2)
    g.cpu.mem_write(reply,b"surHUD_ch_animate\0")
    timer=g.call(g.target(0x613b83),0x1c00ed8,reply)
    assert g.call(0x40b270,timer)==9140
    g.put(scope,0)
    g.put(0x1e0693d,0x3f)
    deliver(10,b"openmenu 13")
    g.put(0x1bf9574,10400)
    g.put(0x1e0693d,0x7f)
    g.call(poll,0,123)
    assert g.call(0x40b270,timer)==9140
    print("PASS: late J2 HUD fragments replay once, stale events expire")
    print("PASS: owner-only armory in both views, host gameplay catcher, native pause fallback")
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
            "host", "join", "options",
            "prof_use", "prof_next", "prof_new", "prof_del", "mode_solo",
            "guest", "device", "take_seat", "release_seat", "guest_next", "guest_device",
        ),
        "coop_lobby": ("survival_setup", "mission_setup"),
        "popup_modechoice_simple_dlc": ("modes",),
        "popup_choose_content_survival_simple": ("pack_survival",),
        "popup_choose_content_mission_simple": ("pack_missions",),
        "popmenu_specops_survival_dlc": ("dlc_survival",),
        "popmenu_specops_mission_dlc": ("dlc_missions",),
        "popmenu_specops_chaos": ("chaos",),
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
        assert "mw3_so_profile" not in menus and "mw3_so_lobby" not in menus
        assert not (menus["main_specops"] in stack and menus["mw3_so_host"] in stack)
        main=("join","modes","survival","missions","survival_setup","mission_setup",
              "dlc_survival","dlc_missions","chaos")
        assert sum(menus["mw3_so_"+s] in stack for s in main)<=1
        for suffix in ("survival","missions"):
            pack=menus["mw3_so_pack_"+suffix]
            if pack in stack:
                assert stack.index(menus["mw3_so_modes"])<stack.index(pack)
            # Listbox uses its own copy of the native installed-map feeder.
            def box(menu):
                return word(word(word(menu+0xac)+34*4)+0x138)
            original=box(menus["popmenu_specops_"+("mission" if suffix=="missions" else suffix)+"_dlc"])
            local=box(menus["mw3_so_dlc_"+suffix])
            assert original!=local and word(original+0x1a0)!=word(local+0x1a0)
        assert len([n for n in menus if n.startswith("mw3_so_")])==24
        # Reference frames 06, 07 and 09 use 1586 x 892. Only compare centered
        # frontend rectangles, never the physical split-screen viewports.
        def check_bounds(suffix, expected):
            menu=menus["mw3_so_"+suffix]
            rectangles=[]
            for i in range(word(menu+0xa8)):
                item=word(word(menu+0xac)+4*i)
                x,y,w,h,ax,ay=struct.unpack("<4fBB",game.read(item+0x18,18))
                if (ax,ay)==(2,2):
                    scale=892/480
                    rectangles.append((793+x*scale,446+y*scale,793+(x+w)*scale,446+(y+h)*scale))
            for target in expected:
                error=min(max(abs(a-b) for a,b in zip(rect,target)) for rect in rectangles)
                assert error<=2, (suffix,target,error)

        check_bounds("modes",[(365,171,1221,721)])
        for kind in ("survival","missions"):
            check_bounds("pack_"+kind,[(551,379,1035,513)])
        for room in ("survival_setup","mission_setup"):
            check_bounds(room,[(0,0,561,892),(0,461,561,671),
                               (1000,130,1468,162),(1000,167,1468,199)])
    print("PASS: menu panels, map preview and player rows within 2 px of reference geometry")
    print("PASS: 24 native priorities, no duplicate local page, private DLC activation handlers")


def mock_prompt_materials(g,base):
    # Recreate resident D3D material handles without accessing the live device.
    cache=base+MENU_OWNER_OFFSET+0x4300+0x208000
    tex=g.model+0x800
    g.put(0x21cd928,tex)
    g.put(0x21d2c34,tex+32)
    g.put(tex+32+0x4c,0x1ffff)
    g.put(tex+32+0x58,tex+160)
    g.put(tex+168,tex+200)
    g.put(tex+200,tex+256)
    for i,val in enumerate((tex,tex+32,tex+200)):g.put(cache+4*i,val)
    for key in range(160):g.put(cache+12+156*key+148,tex+300+4*key)
    return cache


def test_compass_and_identity(path):
    from build_input_test import MENU_DATA_OFFSET, RENDER_PROBE_DATA_OFFSET
    g=Game(path)
    base=g.arena+MENU_DATA_OFFSET
    render=g.arena+RENDER_PROBE_DATA_OFFSET
    pad=render+560
    personal=base+ARMORY_OFFSET+0x216000
    cache=mock_prompt_materials(g,base)
    icon=cache+12+160*(156+4)
    arc=g.model
    g.put(icon+148,g.model+0x900)
    g.put(arc,arc+64)
    g.cpu.mem_write(arc+64,b'hud_weaponbar_circle\0')
    for a,v in ((0x9310f0,2),(0x1e02b0c,4),(g.arena+0x8190,6),
                (pad+16,1),(pad+188,1),(pad+116,1),(pad+184,1),
                (0xa86ac8,g.model),(0xa7610c,g.model)):
        g.put(a,v)
    # Mimic the PC stance notification that remains fully opaque while held.
    g.cpu.mem_write(0x4a2860,b'\xd9\xe8\xc3')
    pics=[]
    def draw(cpu,addr,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        tint=g.word(sp+36)
        alpha=struct.unpack('<f',cpu.mem_read(tint+12,4))[0] if tint else None
        pics.append((g.word(sp+40),*struct.unpack('<4f',cpu.mem_read(sp+4,16)),alpha))
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+4)
    g.cpu.hook_add(UC_HOOK_CODE,draw,begin=0x4343a0,end=0x4343a0)
    def paint(seat,time,pose):
        pics.clear()
        g.put(render+176,seat)
        g.put(0x984b78,time)
        g.put(0x984b94,pose)
        args=struct.unpack('<8I',struct.pack('<8f',100,200,88,56,0,0,1,1))
        g.call(g.target(0x423b7a),*args,0,arc)
        assert pics[0]==(arc,100,200,88,56,None)
        return pics[1:]
    full=[(icon,126,226,36,36,1.)]
    assert paint(1,7000,0)==[] and paint(2,7000,0)==full
    for i,pose in enumerate((2,1,0)):
        t=7200+3000*i
        assert paint(2,t,pose)==[]
        assert paint(2,t+1925,pose)==[(icon,126,226,36,36,.5)]
        assert paint(2,t+2100,pose)==full
    g.put(pad+116,0)
    assert paint(2,17000,0)==[]
    print("PASS: compass center, pose transitions, crossfade, keyboard and controller removal")
    g.put(0x1e06e80,g.model)
    g.put(g.model+12,g.model+64)
    g.cpu.mem_write(0x4fc8e0,b'\x31\xc0\xc3')
    g.cpu.mem_write(personal+16,b'NOVA\0')
    for level,online,count,seat,expected in (
        (b'so_survival_mp_paris',0,2,1,personal+16),
        (b'so_survival_mp_paris',0,2,0,0),
        (b'so_survival_mp_paris',0,1,1,0),
        (b'so_survival_mp_paris',1,2,1,0),
        (b'sp_ny_manhattan',0,2,1,0)):
        g.put(0x9310f0,count)
        g.put(0xa98aac,online)
        g.cpu.mem_write(g.model+64,level+b'\0')
        assert g.call(g.target(0x55f8a9),seat)==expected
    print("PASS: local J2 alias limited to two-player Special Ops, preserves campaign and J1")


def test_prompt_geometry(path):
    """Capture draw calls with a fixed font advance and fake GPU handles."""
    import re
    from build_input_test import MENU_DATA_OFFSET, RENDER_PROBE_DATA_OFFSET
    g=Game(path)
    base=g.arena+MENU_DATA_OFFSET
    pad=g.arena+RENDER_PROBE_DATA_OFFSET+560
    cache=mock_prompt_materials(g,base)
    font=g.model+0x100
    for a,v in ((0x9310f0,2),(0x1e02b0c,4),(g.arena+0x8190,6),(font+4,24),
                (pad+16,1),(pad+188,1),(pad+116,1),(pad+184,1),(pad-560+176,2)):
        g.put(a,v)
    pics,strings,draws=[],[],[]
    def draw(cpu,addr,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        if addr==0x4343a0:
            key,offset=divmod(g.word(sp+40)-cache-12,156)
            assert not offset and 0<=key<160
            pics.append((key,*struct.unpack('<4f',cpu.mem_read(sp+4,16))))
        else:
            text=bytes(cpu.mem_read(g.word(sp+4),128)).split(b'\0')[0]
            if addr==0x444680:
                cpu.reg_write(UC_X86_REG_EAX,len(re.sub(rb'\^[0-9]',b'',text))*10)
            else:
                strings.append(text)
                draws.append(struct.unpack("<4f",cpu.mem_read(sp+16,16)))
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+4)
    for addr in (0x444680,0x4343a0,0x51b100,0x446d40,0x4e2370):
        g.cpu.hook_add(UC_HOOK_CODE,draw,begin=addr,end=addr)
    g.cpu.mem_write(g.source, b"Campaign\\0".replace(b"\\0", bytes(1)))
    for site in (0x428fac, 0x4fc6da, 0x501684):
        args = struct.unpack("<5I", struct.pack("<5f", 100.25, 200.75, 1, 1, 0))
        g.call(g.target(site), g.source, 0x7fffffff, font, *args, g.model, *([0]*8))
        assert draws[-1] == (100, 201, 1, 1), (hex(site), draws[-1])
    draws.clear()
    def paint(text):
        pics.clear()
        strings.clear()
        g.cpu.mem_write(g.source,text+b'\0')
        args=struct.unpack('<5I',struct.pack('<5f',100.25,200.25,1,1,0))
        g.call(g.target(0x428fac),g.source,0x7fffffff,font,*args,g.model,0)
        for _,x,y,w,h in pics:
            assert w==h and x==round(x) and abs(y+h/2-(200-24*.405))<=.5,pics
    for token,idx in ((b'^2[A]^7',0),(b'[LS LEFT]',18),(b'[RS RIGHT]',23),(b'[D-PAD UP]',12)):
        paint(token)
        assert pics==[(idx,100,178,24,24)],pics
    paint(b'Back ^2ESC')
    assert pics[0][0]==1 and pics[0][1]+pics[0][3]==180 and strings==[b'Back ']
    paint(b'Volver ^2ESC')
    assert pics[0][0]==1 and pics[0][1]+pics[0][3]==200 and strings==[b'Volver ']
    paint(b'Pulsa [A] o [X]')
    assert [p[0] for p in pics]==[0,2] and pics[1][1]-pics[0][1]-pics[0][3]==30
    g.put(pad+116,0)
    paint(b'Back ^2ESC')
    assert not pics and strings==[b'Back ^2ESC']
    print("PASS: aligned binding column, baseline, two inline icons, right anchor and PC fallback")
    # 10 glyphs have a 100-unit advance before scaling. The owner of
    # each viewport must keep the left, middle or right screen anchor.
    g.cpu.mem_write(g.source, b"Scoreboard\0")
    for view in (1, 2):
        g.put(pad-560+176, view)
        for width, height in ((1280, 960), (1920, 1080), (1920, 1200), (3440, 1440), (5120, 1440)):
            g.cpu.mem_write(0xb4dc90+32, struct.pack("<ff", width, height))
            for start, anchor in ((30, 0), (width/2-100, .5), (width-230, 1)):
                args = struct.unpack("<5I", struct.pack("<5f", start, 200, 2, 1, 0))
                g.call(g.target(0x428fac), g.source, 0x7fffffff, font, *args, g.model, 0)
                x, y, sx, sy = draws[-1]
                assert abs(sx-1.22) < 1e-5 and sx == sy, draws[-1]
                assert abs(x+anchor*sx*100 - (start+anchor*200)) <= .51, draws[-1]
    print("PASS: square HUD glyphs and all three anchors in both views at five aspect ratios")
    import json
    from pathlib import Path
    folder=Path(__file__).resolve().parents[1]/'assets/playstation'
    catalog=json.loads((folder/'index.json').read_text())
    assert len(catalog)==136 and (folder/'buttons.bgra').read_bytes() in Path(path).read_bytes()
    for a,v in ((pad+116,0x10),(pad+88,1),(pad+16,6),(pad+188,6)):
        g.put(a,v)
    for pid,first,second in ((0x0268,28,29),(0x05c4,48,49),(0x09cc,48,49),
                             (0x0ce6,50,51),(0x0df2,50,51)):
        g.put(pad+128,pid)
        paint(b'[BACK] [START]')
        assert [p[0] for p in pics]==[first,second],(pid,pics)
    for i,token in enumerate('CROSS CIRCLE SQUARE TRIANGLE CREATE OPTIONS L1 R1 L2 R2 L3 R3'.split()):
        paint(('['+token+']').encode())
        assert pics[0][0]==(50+i-4 if i in (4,5) else i+24)
    paint(b'Back ^2ESC')
    assert pics[0][0]==25
    paint(b'Pulsa ^2F5 para preparar')
    assert pics[0][0]==36 and pics[0][3]==30
    paint(b'Resumen de juego ^2G')
    assert pics[0][0]==50 and strings==[b'Resumen de juego ']
    for i,key in enumerate(catalog):
        paint(('[PS:'+key+']').encode())
        assert len(pics)==1 and pics[0][0]==24+i,(key,pics)
    g.put(pad+88,0)
    paint(b'[BACK] [START]')
    assert [p[0] for p in pics]==[4,5],pics
    print("PASS: 136 embedded PS icons, PS3/4/5 system buttons, 12 action labels and generic WinMM isolation")

    # Exercise real CreateTexture / LockRect / UnlockRect calls on both sides
    # of the mip-count boundary. Deliberately give the device padded rows.
    packed=(folder/'buttons.bgra').read_bytes()
    device,texture,vtable,write=g.word(cache),g.model+4096,g.model+8192,g.model+0x10000
    create,lock,unlock=g.source+0x1000,g.source+0x1100,g.source+0x1200
    for a,v in ((device,vtable),(texture,vtable),(vtable+23*4,create),(vtable+19*4,lock),
                (vtable+20*4,unlock),(pad+88,1)):
        g.put(a,v)
    def upload(cpu,addr,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        arg=lambda n:g.word(sp+4*n)
        if addr==create:
            assert (arg(1),arg(2),arg(3),arg(4),arg(6))==(device,width,width,levels,21)
            g.put(arg(8),texture)
            nargs=9
        else:
            assert arg(1)==texture and arg(2)==len(sent)
            side=width>>arg(2)
            pitch=side*4+12
            if addr==lock:
                g.put(arg(3),pitch)
                g.put(arg(3)+4,write)
                cpu.mem_write(write,b'\xaa'*pitch*side)
                nargs=5
            else:
                rows=bytes(cpu.mem_read(write,pitch*side))
                assert all(rows[r+side*4:r+pitch]==b'\xaa'*12 for r in range(0,len(rows),pitch))
                sent.append(b''.join(rows[r:r+side*4] for r in range(0,len(rows),pitch)))
                nargs=2
        cpu.reg_write(UC_X86_REG_EAX,0)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+4+4*nargs)
    for addr in (create,lock,unlock):
        g.cpu.hook_add(UC_HOOK_CODE,upload,begin=addr,end=addr)
    for idx in (0,27,28,135):
        width,levels,length=(128,4,87040) if idx<28 else (64,3,21504)
        offset=min(idx,28)*87040+max(idx-28,0)*21504
        material=cache+12+(24+idx)*156
        g.put(material+148,0)
        sent=[]
        paint(('[PS:'+catalog[idx]+']').encode())
        assert len(sent)==levels and b''.join(sent)==packed[offset:offset+length]
        assert g.word(material+116+12)==length and g.word(material+116+20)==width*65537
        paint(('[PS:'+catalog[idx]+']').encode())  # resident, no duplicate upload
    print("PASS: PS texture data, padded pitch, mip boundaries, lazy upload and reuse")


def test_prompt_routing(path,data):
    """Replay the actual cloned menus in Unicorn. No input is sent to the game."""
    from build_input_test import MENU_DATA_OFFSET, RENDER_PROBE_DATA_OFFSET
    g=Game(path)
    base=g.arena+MENU_DATA_OFFSET
    pad=g.arena+RENDER_PROBE_DATA_OFFSET+560
    ui=0x1c00458
    g.cpu.mem_write(base,bytes(data))
    # A saved front-end arena does not include the separately loaded
    # translation catalog. Restore the two localized keyboard hints.
    import json
    from pathlib import Path
    table = Path(__file__).resolve().parents[1]/"assets"/"languages.json"
    for i, row in enumerate(json.loads(table.read_text(encoding="utf-8"))):
        if row[0] in ("ENTER", "BACKSPACE"):
            g.cpu.mem_write(base+ARMORY_OFFSET+0x217000+204+64*i, row[0].encode()+b"\0")
    state=g.word(base+0x5fc)
    assert base<=state<base+MENU_OWNER_OFFSET
    count=g.word(state+32*28)
    assert count==31,count
    cache=mock_prompt_materials(g,base)
    g.put(base+56,1)
    g.put(base+40,0)
    g.put(base+64,0)
    g.put(ui+0xa7c,1)
    g.put(ui+0xa3c,g.word(base+108))
    tick=g.word(base+44)
    connected=key=0

    def stub(pc,argc,fn):
        def run(cpu,addr,size,user):
            sp=cpu.reg_read(UC_X86_REG_ESP)
            cpu.reg_write(UC_X86_REG_EAX,fn(sp))
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+4+4*argc)
        g.cpu.hook_add(UC_HOOK_CODE,run,begin=pc,end=pc)
    for offset,argc,fn in (
        (0x7e224c,0,lambda sp:tick),
        (0x7e2364,0,lambda sp:1),
        (0x7e2280,0,lambda sp:7),
        (base+0x260,1,lambda sp:0x8000 if g.word(sp+4)==key else 0),
        (base+0x264,2,lambda sp:g.put(g.word(sp+8),7) or 1),
    ):
        pc=g.source+0x800+argc*0x100+(offset&255)
        g.put(offset,pc)
        stub(pc,argc,fn)
    stub(guest_input_entry(path,g),0,lambda sp:connected)
    poll=0x4d01c5+struct.unpack("<i",g.cpu.mem_read(0x4d01c1,4))[0]+0x40
    def frame(pads,gesture,host=False,guest=False,primary_ps=0,second_ps=0):
        nonlocal connected
        connected=pads
        g.put(pad+236,gesture)
        g.call(poll,0,0)
        for i in range(count):
            group=state+i*28
            parts,n,button,second,column,token,original=struct.unpack("<IIIBB2xII",g.cpu.mem_read(group,24))
            use_pad=guest if second else host
            if column:
                label=g.word(parts+4*n)
                x,y,w,h=struct.unpack("<4f",g.cpu.mem_read(label+0x18,16))
                assert g.word(label+0xc8)==(9 if use_pad else 8)
                assert (x,w)==((36,18) if use_pad else (37,86))
                _, ty, _, th = struct.unpack("<4f", g.cpu.mem_read(g.word(parts)+0x18, 16))
                assert y+h/2 == ty+th/2, (i, y, h, ty, th)
            assert n==1 and bool(g.word(g.word(parts)+72)&4)==use_pad,(i,n,gesture)
            assert bool(g.word(g.word(parts+4)+72)&4)!=use_pad
            if use_pad:
                ps=second_ps if second else primary_ps
                icon=24+button if ps else button
                if ps>3 and button==4:icon=48+2*(ps-4)
                assert g.word(g.word(parts)+0xa0)==cache+12+icon*156,(i,button,ps)
            addr=g.word(token+8)
            if use_pad:
                if not ps:assert addr==original
            else:
                text=bytes(g.cpu.mem_read(addr,12)).split(b"\0")[0]
                keys=(b"TAB",b"BACKSPACE",b"F2",b"F3") if second else (b"ENTER",b"ESC",b"[X]",b"[Y]",b"G")
                assert text==keys[button],(i,text)
    # Start from a neutral frame regardless of the last live input device.
    g.put(state+32*28+20,0xffffffff)  # force rebinding cached labels for the tested image
    frame(0,0)
    frame(1,1<<16)  # idle pad
    frame(1,(1<<16)|1,True)
    frame(1,1<<16,True)
    key=13
    frame(1,1<<16)
    key=0
    frame(1,(1<<16)|2,True)
    g.put(ui+0x10,0x42c80000)
    frame(1,(1<<16)|2)  # real cursor moved, held direction cannot reclaim focus
    frame(1,(1<<16)|4,True)
    g.put(ui+0xa3c,g.word(base+72))
    key=9
    frame(1,1<<16,True) # J2 Tab does not steal J1's pad
    key=0
    frame(0,0)
    frame(1,1<<16)
    g.put(base+40,6)
    frame(0x11,1<<16,False,True)
    frame(0x11,(1<<16)|8,True,True)
    frame(1,1<<16,True,False)
    g.put(base+40,5)
    frame(1,1<<16,True,False)
    frame(0,0)
    g.put(base+40,0)
    g.put(ui+0xa3c,g.word(base+72))
    frame(0x10,0)
    frame(0x10,0x10<<24,False,True)
    frame(0,0)
    print("PASS: 31 prompt groups, idle pad, keyboard, mouse, unplug, reconnect and mixed seats")
    g.put(pad+88,3)
    g.put(pad+128,0x0268)
    g.put(pad+132,0x0ce6)
    frame(0x30,0x10<<24,False,True,0,3)
    frame(0x30,0x20<<24,False,True,0,5)
    g.put(base+40,7)
    frame(0x31,(1<<16)|1,True,True,0,5)
    frame(0x31,(6<<16)|4,True,True,3,5)
    g.put(pad+128,0x05c4)
    frame(0x31,6<<16,True,True,4,5)
    g.put(base+40,1)
    frame(0x31,6<<16,True,True,4,0)
    frame(1,0,False,True)
    print("PASS: PS waiting, PS3 and PS5 simultaneously, PS4 hot swap and keyboard host with Xbox guest")
    # Feed the evaluated native rectangles, not the unexpanded template rows.
    # Verify both local coordinates and the final position after IW5 adds
    # the parent again. The old prompt crossed the title in the first row.
    g.put(base+40,0)
    frame(0,0)
    frame(1,(1<<16)|1,True)
    def popup(name,parent,rows,count):
        panel=g.model+0x2000
        pointers=panel+0x200
        g.cpu.mem_write(panel,bytes(0x3000))
        g.put(panel+4,panel+0x100)
        g.cpu.mem_write(panel+0x100,name+b'\0')
        g.cpu.mem_write(panel+8,struct.pack('<4fBB',*parent,2,2))
        g.put(panel+0xa8,count)
        g.put(panel+0xac,pointers)
        g.put(ui+0xa3c,panel)
        for index,rect in rows:
            button=panel+0x400+index*0x180
            g.put(pointers+4*index,button)
            g.put(button+0x100,button)
            g.cpu.mem_write(button+4,struct.pack('<4fBB',*rect,2,2))
        for index,row in rows:
            button=g.word(pointers+4*index)
            g.put(button+0x48,6)
            g.call(poll,0,0)
            assert g.word(panel+0xa8)==count+1
            glyph=g.word(g.word(panel+0xac)+4*count)
            assert g.word(glyph+0x48)&4
            x,y,w,h=struct.unpack('<4f',g.cpu.mem_read(glyph+4,16))
            left,top=struct.unpack('<2f',g.cpu.mem_read(glyph+0x18,8))
            assert abs(x-(parent[0]+left))<.001 and abs(y-(parent[1]+top))<.001
            assert x+w==parent[0]+parent[2]-8 and row[1]-.001<=y and y+h<=row[1]+row[3]+.001
            g.put(button+0x48,4)
        return glyph
    mode=popup(b'popup_modechoice_dlc',(-230,-148,460,296),
               [(5+2*i,(-230,-122.333+88*i,460,88)) for i in range(3)],24)
    content=popup(b'popup_choose_content_survival',(-130,-36,260,72),
                  [(10+2*i,(-122,-10.333+22*i,260,22)) for i in range(2)],14)
    assert not g.word(mode+0x48)&4
    connected=0
    g.put(pad+236,0)
    g.call(poll,0,0)
    assert not g.word(content+0x48)&4
    print("PASS: native mode and content confirm icons stay in their own row, hide underneath a modal and on unplug")
    # Replay seat changes. A host control survives the swap, a disappearing
    # guest control must not leave the native cursor at a stale item index.
    join = g.word(base+72)
    g.put(ui+0xa3c, join)
    g.put(ui+0xa7c, 1)
    def swap(slot):
        nonlocal tick, connected
        tick = (tick+17) & 0xffffffff
        connected = 0
        g.put(base+40, slot)
        g.call(poll, 0, 0)
        ptr = g.word(join+0xac)
        return [g.word(ptr+4*i) for i in range(g.word(join+0xa8))]
    def select(items, index):
        for pos, item in enumerate(items):
            g.put(item+0x48, (g.word(item+0x48) & ~3) | (2 if pos==index else 0))
        g.put(g.word(join)+0x68, index)
    # The snapshot only includes MenuStorage. Rebind the join button name
    # from the old code image and detach fastfile-owned names outside it.
    ptr = g.word(base+92)
    join_key = g.source+0x1200
    g.cpu.mem_write(join_key, b"join_guest\0")
    for i in range(g.word(base+100)):
        item = g.word(ptr+4*i)
        if g.word(item+0xb8)==1 and struct.unpack("<f", g.cpu.mem_read(item+0x1c, 4))[0] == 83:
            g.put(item, join_key)
        elif not base <= g.word(item) < base+len(data):
            g.put(item, 0)
    waiting = swap(0)
    select(waiting, 12)
    joined = swap(5)
    assert len(joined) > len(waiting)
    assert joined[12] == waiting[12] and g.word(g.word(join)+0x68) == 12
    assert [item for item in joined if g.word(item+0x48) & 2] == [waiting[12]]
    guest_only = next(i for i,item in enumerate(joined)
                      if item not in waiting and g.word(item+0xb8)==1)
    select(joined, guest_only)
    remaining = swap(0)
    assert remaining == waiting and not g.word(joined[guest_only]+0x48) & 3
    cursor = g.word(g.word(join)+0x68)
    assert cursor < len(waiting) and g.word(waiting[cursor]) == join_key
    print("PASS: join list changes retain the host action and release departed guest focus")


def test_live_operation_flow(path, pid):
    """Inspect the local menu graph even after the engine unloads the frontend.

    Only dereference cloned handlers in MenuStorage. Stock menu pointers can
    already be invalid when this runs during a match.
    """
    import pefile
    from build_input_test import MENU_DATA_OFFSET
    from observe_iw5 import ProcessReader

    pe=pefile.PE(path,fast_load=True)
    base=pe.OPTIONAL_HEADER.ImageBase + next(
        section.VirtualAddress for section in pe.sections if section.Name.rstrip(b"\0")==b".iw5in"
    ) + MENU_DATA_OFFSET
    with ProcessReader(pid) as game:
        data=game.read(base,MENU_OWNER_OFFSET)

        def word(a):
            assert base<=a<=base+len(data)-4,hex(a)
            return struct.unpack_from("<I",data,a-base)[0]

        def script(h):
            if not base<=h<base+len(data):
                return b""
            if word(h)==3:
                # The original availability check guards the Chaos map route.
                items=word(h+4)
                fallback=word(items+8)
                assert word(fallback+4)==2
                h=word(fallback)
            assert word(h)==1
            handler=word(word(h+4))
            assert word(handler+4)==0
            return game.read(word(handler),512).split(b"\0",1)[0]

        def panel(offset,suffix):
            menu=word(base+offset)
            assert game.read(word(menu+4),64).split(b"\0",1)[0]==b"mw3_so_"+suffix
            window=word(menu)
            count=word(menu+0xa8)
            assert 0<count<=256
            actions=[]
            hitboxes=[]
            for j in range(count):
                item=word(word(menu+0xac)+4*j)
                assert word(item+0xec)==menu
                action=script(word(item+0x100))
                if action:
                    actions.append(action)
                    hitboxes.append(struct.unpack_from("<4f",data,item+0x18-base))
            if suffix==b"modes":
                assert hitboxes==[(-230.,-124.+88*j,460.,88.) for j in range(3)],hitboxes
            if suffix.endswith(b"_setup"):
                rows=[0,1,5] if suffix.startswith(b"survival") else [0,1,3,4,5]
                assert hitboxes[:len(rows)]==[(-427.,-170.+j*20,302.,20.) for j in rows]
            return actions,script(word(window+0x24))

        assert word(base)==4
        join,leave=panel(72,b"join")
        assert b'"open" "main_specops"' in leave
        forward=b'"close" "mw3_so_join" ; "open" "mw3_so_modes"'
        if word(base+40):
            assert sum(forward in a for a in join)==2
        else:
            assert not any(forward in a for a in join)
        modes,back=panel(108,b"modes")
        assert b'"open" "mw3_so_join"' in back
        for i,(name,total) in enumerate(((b"survival",16),(b"missions",48))):
            assert b'"open" "mw3_so_pack_'+name+b'"' in modes[i]
            assert b'"open" "mw3_so_chaos"' in modes[2]
            maps,back=panel(112+4*i,name)
            assert b'"open" "mw3_so_modes"' in back
            setup=(b"mission" if i else name)+b"_setup"
            assert len(maps)==total+2
            assert b'"open" "popup_summary_so_ss"' in maps[-2]
            assert maps[-1]==back
            for action in maps[:-2]:
                assert b'"close" "mw3_so_'+name+b'" ; "open" "mw3_so_'+setup+b'"' in action
                assert b'"setdvar" "ui_load_so_level" "so_' in action
            actions,back=panel(120+4*i,setup)
            targets=[name,b"dlc_"+name]+([b"chaos"] if not i else [])
            assert any(b'"open" "mw3_so_'+t+b'"' in back for t in targets)
            assert b'"devmap dvarstring(ui_load_so_level)"' in actions[0]
            assert b'"open" "mw3_so_modes"' in actions[1]
            assert b'"open" "specops_barracks"' in actions[-3]
            assert b'"open" "popup_summary_so_ss"' in actions[-2]
            assert actions[-1]==back
            assert len(actions)==(7 if i else 5)
            if i:
                for seat in (1,2):
                    assert b'splitscreen_difficulty_p%d"'%seat in actions[seat+1]
    print("PASS: local sign-in, three mode hitboxes, 64 base map actions, back routes and operation controls")
    test_prompt_routing(path,data)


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
    test_guest_hud(args.executable)
    test_guest_inventory(args.executable)
    test_hud(args.executable)
    test_controllers(args.executable)
    test_short_guest_press(args.executable)
    test_hand_time(args.executable)
    test_guest_shop(args.executable)
    test_guest_profile(args.executable)
    test_pause_profile(args.executable)
    test_guest_queued_buttons(args.executable)
    test_idle_guest_loadout(args.executable)
    test_guest_replay(args.executable)
    test_campaign(args.executable)
    test_gamepad_feedback(args.executable)
    test_host_cycle(args.executable)
    test_guest_cycle(args.executable)
    test_pad_options(args.executable)
    test_pair_routing(args.executable)
    test_native_pad_bridge(args.executable)
    test_desktop_owner(args.executable)
    test_prompt_geometry(args.executable)
    test_compass_and_identity(args.executable)
    test_mixed_font_width(args.executable)
    test_menu_bounds(args.executable)
    test_visible_focus(args.executable)
    test_campaign_pointer(args.executable)
    test_languages_page(args.executable)
    test_text_fit(args.executable)
    test_language_channels(args.executable)
    test_split_labels(args.executable)
    test_use_reload(args.executable)
    test_keypad_and_arrows(args.executable)
    test_mixed_controllers(args.executable)
    if args.menus_pid or args.resistance_pid:
        test_live_operation_flow(args.executable, args.menus_pid or args.resistance_pid)
    if args.menus_pid:
        test_live_menu_priorities(args.menus_pid)
    if args.resistance_pid:
        test_live_resistance_input(args.executable, args.resistance_pid)
