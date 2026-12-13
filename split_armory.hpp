// Local Survival stores. IW5 hardcodes the PC UI address in OpenPopup,
// KeyEvent and Paint. Keep a second native registry with independent mutable
// objects, then bind it only for the duration of those calls on the UI thread.
#pragma once
namespace armory {
constexpr U32 uiSize=0x2298, poolSize=0x200000;
struct Panel {
    alignas(4) Byte ui[uiSize];
    U32 mode,catcher;
};
struct State {
    U32 active,bound,sourceCount;
    const Byte* source;
    Panel guest,host;
    alignas(4) Byte pool[poolSize];
};
static_assert(sizeof(State)<=0x205000); // Input, motor state and icon materials follow this pool.
inline State& state() { return *reinterpret_cast<State*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET); }
inline Byte* ui() { return reinterpret_cast<Byte*>(contextAddress); }
inline U32& mode() { return *reinterpret_cast<U32*>(0x1C0AD14); }
inline U32& keys() { return *reinterpret_cast<U32*>(P1_KEYCATCHERS_ADDRESS); }
inline bool isShop(const char* name) { return startsWith(name,"survival_armory_"); }
inline void publish(U32 mask) {
    auto& tag=*reinterpret_cast<U32*>(SPLIT_MENU_OWNER);
    if (tag!=mask) *reinterpret_cast<U32*>(SPLIT_MENU_OWNER+0x18)=0;
    tag=mask;
}
inline void retire() {
    state().active=0;
    publish(local_menu::owner()&1);
}
inline U32 view() {
    return *reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS-560+176);
}
inline void transfer(Byte* dst,const Byte* src,U32 bytes) {
    U32 words=bytes/4;
    asm volatile("cld; rep movsl" : "+D"(dst), "+S"(src), "+c"(words) :: "memory","cc");
}
struct Pool {
    Byte* next;
    U32 left;
    Byte* clone(const Byte* src,U32 size) {
        if (!src || size>left) return nullptr;
        Byte* dst=next;
        transfer(dst,src,size);
        next+=size;
        left-=size;
        return dst;
    }
};
// Menu scripts and materials are immutable. Item windows, focus flags,
// transition records and parent links must never point at the host's copy.
bool prepare(const Byte* requested) {
    auto& s=state();
    const U32 count=field<U32>(ui(),menuListCount);
    if (!requested || !count || count>640 || s.bound) return false;
    if (s.active) return true;
    s.guest={};
    transfer(s.guest.ui,ui(),menuList);
    Pool pool{s.pool,poolSize};
    bool found=false;
    for (U32 i=0;i<count;++i) {
        auto* original=field<const Byte*>(ui(),menuList+i*4);
        if (!original || !isShop(field<const char*>(original,4))) continue;
        if (original==requested) found=true;
        auto* menu=pool.clone(original,menuSize);
        if (!menu) return false;
        auto& data=field<Byte*>(menu,0);
        data=pool.clone(data,menuDataSize);
        if (!data) return false;
        field<U32>(menu,0x4c)&=~6u;
        const U32 items=field<U32>(menu,menuItemCount);
        if (items>pool.left/itemSize) return false;
        auto& list=field<Byte**>(menu,menuItems);
        if (items) {
            list=reinterpret_cast<Byte**>(pool.clone(reinterpret_cast<Byte*>(list),items*4));
            if (!list) return false;
        }
        for (U32 j=0;j<items;++j) {
            auto* item=pool.clone(list[j],itemSize);
            if (!item) return false;
            field<Byte*>(item,itemParent)=menu;
            field<U32>(item,0x4c)&=~2u;
            list[j]=item;
        }
        auto& n=field<U32>(s.guest.ui,menuListCount);
        field<Byte*>(s.guest.ui,menuList+n++*4)=menu;
    }
    if (!found) return false;
    s.sourceCount=count;
    s.source=requested;
    return true;
}
bool valid() {
    auto& s=state();
    if (!s.active || !twoLocalClients() || s.sourceCount!=field<U32>(ui(),menuListCount)) return false;
    for (U32 i=0;i<s.sourceCount;++i)
        if (field<const Byte*>(ui(),menuList+i*4)==s.source) return true;
    return false;
}
struct Binding {
    bool entered;
    explicit Binding(bool enable):entered(enable && !state().bound) {
        if (!entered) return;
        auto& s=state();
        s.bound=1;
        auto& h=s.host;
        auto& g=s.guest;
        transfer(h.ui,ui(),uiSize);
        h.mode=mode();
        h.catcher=keys()&16u;
        // Refresh the native frame clocks, retaining the second cursor.
        transfer(g.ui,h.ui,16);
        transfer(ui(),g.ui,uiSize);
        mode()=g.mode;
        keys()=(keys()&~16u)|g.catcher;
    }
    ~Binding() {
        if (!entered) return;
        auto& s=state();
        transfer(s.guest.ui,ui(),uiSize);
        s.guest.mode=mode();
        s.guest.catcher=keys()&16u;
        transfer(ui(),s.host.ui,uiSize);
        mode()=s.host.mode;
        keys()=(keys()&~16u)|s.host.catcher;
        s.bound=0;
    }
    Binding(const Binding&)=delete;
};
inline bool focused() {
    const auto* guest=state().guest.ui;
    const U32 n=field<U32>(guest,menuStackCount);
    return n && n<=16 && reinterpret_cast<const void*(*)(const Byte*)>(0x547980)(guest);
}
} // namespace armory

// On PC, native events always enter UI slot zero. Only switch the menu
// stack over for the duration of a physical input event. When J1 is
// shopping alone, the guest's mouse must keep driving gameplay.
namespace armory {
struct DesktopEvent {
    U32 shops;
    Binding bind;
    U32 saved;
    DesktopEvent():shops(local_menu::owner() && local_menu::guestPC() && twoLocalClients()
        ? local_menu::owner() : 0),bind((shops&2) && valid()),saved(keys()&16u) {
        if (shops==1) keys()&=~16u;
    }
    ~DesktopEvent() { if (shops==1) keys()=(keys()&~16u)|saved; }
};
}
extern "C" U32 split_mouse_event(U32 x,U32 y,U32 dx,U32 dy) {
    if ((dx || dy) && reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS)->status!=4 &&
            !twoLocalClients()) *reinterpret_cast<U32*>(HOST_PAD_ACTIVE)=0;
    armory::DesktopEvent event;
    return reinterpret_cast<U32(*)(U32,U32,U32,U32)>(0x47e700)(x,y,dx,dy);
}
extern "C" void split_keyboard_event(U32 client,U32 key,U32 down,U32 time) {
    if (down && reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS)->status!=4 && !twoLocalClients()) {
        const auto physical=*reinterpret_cast<GetKeyState const*>(GUEST_INPUT_STATE_ADDRESS+4);
        if (physical && (physical(1)<0 || physical(13)<0 || physical(27)<0 ||
                physical(38)<0 || physical(40)<0)) *reinterpret_cast<U32*>(HOST_PAD_ACTIVE)=0;
    }
    armory::DesktopEvent event;
    reinterpret_cast<void(*)(U32,U32,U32,U32)>(0x541020)(client,key,down,time);
}
extern "C" U32 split_physical_ui(U32 client,U32 mask) {
    if (!client && local_menu::owner() && local_menu::guestPC() && twoLocalClients())
        return (local_menu::owner()>>1)&1;
    return reinterpret_cast<U32(*)(U32,U32)>(0x416150)(client,mask);
}
