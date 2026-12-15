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

// 485A78 loads ui/hud.txt and ui/patch_hud.txt into a 0x2298-byte
// context. 626D64 enumerates +38 using the count at +A38. Window flags
// are indexed separately by the physical UI slot (44C892 and 6256F2).
// PC assets have room for slot zero only. Each context therefore needs
// its own mutable windows, even though both use slot zero internally.
struct Menu;
struct Item {
    U32 beforeParent[0xec/4];
    Menu* parent;
    U32 rest[(0x180-0xf0)/4];
};
struct Menu {
    U32* transitions;
    const char* name;
    U32 window[(0x4c-8)/4];
    U32 flags;
    U32 style[(0xa8-0x50)/4];
    U32 count;
    Item** items;
};
struct Interface {
    U32 slot;
    U32 header[(0x38-4)/4];
    Menu* menus[640];
    U32 count;
};
static_assert(sizeof(Menu)==0xb0 && sizeof(Item)==0x180);
static_assert(__builtin_offsetof(Menu,flags)==0x4c);
static_assert(__builtin_offsetof(Interface,count)==0xa38);

bool pauseOverlay(const char* name) {
    if (!name) return false;
    for (const char c : "pause_blur")
        if (*name++!=c) return false;
    return true;
}

struct Arena {
    U32* next;
    U32 remaining;
    void* copy(const void* src, U32 bytes) {
        if (!src || bytes>remaining) return nullptr;
        U32* dst=next;
        next+=bytes/4;
        remaining-=bytes;
        U32 words=bytes/4;
        U32* out=dst;
        asm volatile("cld; rep movsl" : "+D"(out), "+S"(src), "+c"(words) :: "memory","cc");
        return dst;
    }
};

void registerGuestHud() {
    if (*reinterpret_cast<const unsigned char*>(0xA98AAC) ||
        *reinterpret_cast<const U32*>(0x9310F0)!=2) return;
    auto& primary=*reinterpret_cast<const Interface*>(HUD_INTERFACE);
    auto& guest=*reinterpret_cast<Interface*>(HUD_INTERFACE+0x2298);
    // Native level initialization clears both interfaces. Publish only a
    // complete list. Never reuse the previous map's asset pointers.
    guest.count=0;
    if (!primary.count || primary.count>640) return;
    Arena pool{reinterpret_cast<U32*>(HUD_DATA+sizeof(Hud)),0x80000};
    for (U32 i=0;i<primary.count;++i) {
        auto* menu=static_cast<Menu*>(pool.copy(primary.menus[i],sizeof(Menu)));
        if (!menu || menu->count>pool.remaining/sizeof(Item)) return;
        // The PC pause handler closes this overlay only on its own interface.
        // Leaving it open makes 620470 contribute 4.8 to every guest camera
        // at 5758C6. Pause itself is drawn by the global PC interface.
        if (pauseOverlay(menu->name)) menu->flags &= ~6u; // 4863E0
        // The menu data owns four 24-byte transition records starting
        // at +6C (421660). Strings, materials and scripts stay engine-owned.
        menu->transitions=static_cast<U32*>(pool.copy(menu->transitions,0xd4));
        if (!menu->transitions) return;
        if (menu->count) {
            menu->items=static_cast<Item**>(pool.copy(menu->items,menu->count*sizeof(Item*)));
            if (!menu->items) return;
        }
        for (U32 j=0;j<menu->count;++j) {
            auto* item=static_cast<Item*>(pool.copy(menu->items[j],sizeof(Item)));
            if (!item) return;
            item->parent=menu; // 6256AB
            menu->items[j]=item;
        }
        guest.menus[i]=menu;
    }
    guest.slot=0;
    guest.count=primary.count;
}
U32 tid() { U32 id; asm volatile("movl %%fs:0x24, %0":"=r"(id)); return id; }

// IW5's PC aspect presets can select a non-square pixel width. Keep full
// bleed backgrounds in native units. Hit tests and labels share the inverse.
void uniform(ScreenPlacement& p,float scale) {
    p.scaleVirtualToReal[0]=p.scaleVirtualToReal[1]=scale;
    p.scaleRealToVirtual[0]=p.scaleRealToVirtual[1]=1.f/scale;
    p.subScreenLeft=(p.realViewportSize[0]-640.f*scale)*.5f;
    for (U32 axis=0;axis<2;++axis) {
        const float base=p.realViewportBase[axis], inv=p.scaleRealToVirtual[axis];
        p.virtualViewableMin[axis]=(p.realViewableMin[axis]-base)*inv;
        p.virtualViewableMax[axis]=(p.realViewableMax[axis]-base)*inv;
        p.virtualTweakableMin[axis]=(p.realTweakableMin[axis]-base)*inv;
        p.virtualTweakableMax[axis]=(p.realTweakableMax[axis]-base)*inv;
    }
}
void squarePixels(U32 address) {
    auto& p=*reinterpret_cast<ScreenPlacement*>(address);
    const float w=p.realViewportSize[0], h=p.realViewportSize[1];
    if (!(w>=2 && h>=2)) return;
    const float fit=w/640.f<h/480.f ? w/640.f : h/480.f;
    if (__builtin_fabsf(p.scaleVirtualToReal[0]-fit)<.00001f &&
        __builtin_fabsf(p.scaleVirtualToReal[1]-fit)<.00001f) return;
    uniform(p,fit);
}
void prepare(ScreenPlacement& p, const ScreenPlacement& original, U32 seat) {
    p = original;
    const float w=p.realViewportSize[0], h=p.realViewportSize[1];
    if (!(w>=2 && h>=2)) return;
    const U32 height=static_cast<U32>(h);
    const float rows=static_cast<float>(seat ? height-height/2 : height/2);
    // Keep the real safe-area anchors and increase only the uniform HUD scale.
    const float fit=w/640.f < rows/480.f ? w/640.f : rows/480.f;
    // Match both axes and preserve the same physical safe-area anchors on
    // odd-height outputs. The frontend still uses its stock placement.
    const float scale=fit*1.36f < w/640.f ? fit*1.36f : w/640.f;
    const float ratio=rows/h;
    p.realViewportBase[1]*=ratio;
    p.realViewportSize[1]=rows;
    p.realViewableMin[1]*=ratio;
    p.realViewableMax[1]*=ratio;
    p.realTweakableMin[1]*=ratio;
    p.realTweakableMax[1]*=ratio;
    p.scaleVirtualToFull[0]=w/640.f;
    p.scaleVirtualToFull[1]=rows/480.f;
    uniform(p,scale);
}
}
extern "C" __attribute__((section(".entry"))) U32 split_hud(U32 tag) {
    if (tag==4) {
        squarePixels(0xB4DC90);
        squarePixels(0xB4DD00);
        squarePixels(0xB4DD70);
        return 0;
    }
    if (tag==3) { registerGuestHud(); return 0; }
    Hud& s=hud();
    // Input can arrive between render passes, even before this seat has
    // painted once. Recompute the same layout without entering a draw scope.
    if (tag==5 || tag==6) {
        auto& view=s.seats[tag-5].view;
        prepare(view,*reinterpret_cast<const ScreenPlacement*>(0xB4DC90),tag-5);
        return reinterpret_cast<U32>(&view);
    }
    if (tag==0 || tag>2) { s.thread=0; return 0; }
    const U32 seat=tag-1;
    Pair& p=s.seats[seat];
    prepare(p.view,*reinterpret_cast<const ScreenPlacement*>(0xB4DC90),seat);
    prepare(p.full,*reinterpret_cast<const ScreenPlacement*>(0xB4DD70),seat);
    s.active=&p;
    s.thread=tid();
    return 0;
}
