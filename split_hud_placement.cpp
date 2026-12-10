// Scoped IW5 HUD layouts. Native ScreenPlacement getters return the owning
// player's pair during the game draw, and the stock addresses at other times.
using U32 = unsigned;
struct ScreenPlacement {
    float scaleVirtualToReal[2];   // +0x00
    float scaleVirtualToFull[2];   // +0x08
    float scaleRealToVirtual[2];   // +0x10
    float realViewportBase[2];     // +0x18
    float realViewportSize[2];     // +0x20
    float virtualViewableMin[2];   // +0x28
    float virtualViewableMax[2];   // +0x30
    float realViewableMin[2];      // +0x38
    float realViewableMax[2];      // +0x40
    float virtualTweakableMin[2];  // +0x48
    float virtualTweakableMax[2];  // +0x50
    float realTweakableMin[2];     // +0x58
    float realTweakableMax[2];     // +0x60
    float subScreenLeft;           // +0x68
};
static_assert(sizeof(ScreenPlacement) == 0x6C);



namespace {
struct Pair { ScreenPlacement view, full; };
struct Hud { U32 thread; Pair* active; Pair seats[2]; };
static_assert(sizeof(Hud)==440);
Hud& hud() { return *reinterpret_cast<Hud*>(HUD_DATA); }
U32 tid() { U32 id; asm volatile("movl %%fs:0x24, %0":"=r"(id)); return id; }

void prepare(ScreenPlacement& p, const ScreenPlacement& original, U32 seat) {
    p = original;
    const float w=p.realViewportSize[0], h=p.realViewportSize[1];
    if (!(w>=2 && h>=2)) return;
    const U32 height=static_cast<U32>(h);
    const float rows=static_cast<float>(seat ? height-height/2 : height/2);
    // Keep the real safe-area anchors and increase only the uniform HUD scale.
    const float fit=w/640.f < rows/480.f ? w/640.f : rows/480.f;
    const float scale=fit*1.10f < w/640.f ? fit*1.10f : w/640.f;
    const float ratio=rows/h;
    p.realViewportBase[1]*=ratio;
    p.realViewportSize[1]=rows;
    p.realViewableMin[1]*=ratio;
    p.realViewableMax[1]*=ratio;
    p.realTweakableMin[1]*=ratio;
    p.realTweakableMax[1]*=ratio;
    p.scaleVirtualToReal[0]=scale;
    p.scaleVirtualToReal[1]=scale;
    p.scaleRealToVirtual[0]=1.f/scale;
    p.scaleRealToVirtual[1]=1.f/scale;
    p.scaleVirtualToFull[0]=w/640.f;
    p.scaleVirtualToFull[1]=rows/480.f;
    p.subScreenLeft=(w-640.f*scale)*0.5f;
    for (U32 axis=0;axis<2;++axis) {
        const float base=p.realViewportBase[axis], inv=p.scaleRealToVirtual[axis];
        p.virtualViewableMin[axis]=(p.realViewableMin[axis]-base)*inv;
        p.virtualViewableMax[axis]=(p.realViewableMax[axis]-base)*inv;
        p.virtualTweakableMin[axis]=(p.realTweakableMin[axis]-base)*inv;
        p.virtualTweakableMax[axis]=(p.realTweakableMax[axis]-base)*inv;
    }
}
}
extern "C" __attribute__((section(".entry"))) void split_hud(U32 tag) {
    Hud& s=hud();
    if (tag==0 || tag>2) { s.thread=0; return; }
    const U32 seat=tag-1;
    Pair& p=s.seats[seat];
    prepare(p.view,*reinterpret_cast<const ScreenPlacement*>(0xB4DC90),seat);
    prepare(p.full,*reinterpret_cast<const ScreenPlacement*>(0xB4DD70),seat);
    s.active=&p;
    s.thread=tid();
}
