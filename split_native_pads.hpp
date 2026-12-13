#pragma once
#if MENU_DATA_ADDRESS
namespace native_ps {
using namespace pad_api;
struct State {
    Driver call;
    Frame frame[4];
    U32 mask,legacy,sony,product[4],vp[4],port[4];
};
static_assert(sizeof(State)<=0xc00);
inline State& state() {
    return *reinterpret_cast<State*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x207400);
}
template<class Address,class Load>
void load(Module kernel,Address addr,Load loadEx) {
    using FileName=U32 (__attribute__((stdcall)) *)(Module,wchar_t*,U32);
    auto fileName=reinterpret_cast<FileName>(addr(kernel,"GetModuleFileNameW"));
    if (!loadEx || !fileName) return;
    wchar_t path[512];
    U32 n=fileName(nullptr,path,512);
    if (n>=512) return;
    while (n && path[n-1]!=L'\\' && path[n-1]!=L'/') --n;
    constexpr wchar_t tail[]=L"mw3-pads\\MW3Pads.dll";
    if (!n || n+sizeof(tail)/sizeof(*tail)>512) return;
    memcpy(path+n,tail,sizeof(tail));
    if (auto dll=loadEx(path,nullptr,0x900)) {
        auto fn=reinterpret_cast<Driver>(addr(dll,"MW3Pads"));
        if (fn && fn(Start,abi,nullptr)==abi) state().call=fn;
    }
}
inline void remember(const GuestInput& input) {
    auto& s=state();
    s.legacy=input.connectedMask>>4;
    s.sony=input.joyIsSonyMask;
    for (U32 i=0;i<4;++i) s.product[i]=input.joySonyPid[i];
}
inline bool has(U32 slot) {
    return slot>=6 && slot<=9 && (state().mask&(1u<<(slot-6)));
}
inline U32 prompt(U32 model) {
    if (model==DS2) return 2;
    if (model<=DS3) return 0x0268;
    if (model==Edge) return 0x0df2;
    if (model==Sense) return 0x0ce6;
    return model==DS4v2 ? 0x09cc : 0x05c4;
}
void refresh(GuestInput& input) {
    auto& s=state();
    if (!s.call) return;
    Frame incoming[4];
    const U32 live=s.call(Read,abi,incoming)&15;
    if (!live && !s.mask) return;
    // Keep other legacy controllers at their original index. Prefer a matching
    // WinMM product for the first assignment, then retain the instance's slot.
    U32 legacy=s.legacy,used=0,next=0;
    for (U32 i=0;i<4;++i) if (live&(1u<<i)) {
        U32 match=0;
        for (U32 j=0;j<4;++j) if (legacy&(1u<<j)) {
            if (s.vp[j]==((incoming[i].vendor<<16)|incoming[i].product)) {
                match=1u<<j; break;
            }
        }
        if (!match) match=legacy&s.sony;
        if (match) legacy&=~(match&-match);
        for (U32 j=0;j<4;++j) if ((s.mask&(1u<<j)) && s.frame[j].instance==incoming[i].instance) {
            used|=1u<<i; next|=1u<<j; s.port[j]=i; break;
        }
    }
    for (U32 i=0;i<4;++i) if ((live&~used)&(1u<<i)) {
        U32 free=15u&~(next|legacy);
        if (!free) free=15u&~next;
        const U32 j=(free&(1u<<i)) ? i : __builtin_ctz(free);
        next|=1u<<j;
        s.port[j]=i;
    }
    // An unplug must not immediately hand the seat to a stale WinMM sample.
    if (s.mask&~next) {
        s.legacy&=~(s.mask&~next);
        legacy=0;
        input.joyCapsScanned=0;
    }
    s.mask=next;
    input.connectedMask=(input.connectedMask&15u)|((next|legacy)<<4);
    input.joyIsSonyMask=(s.sony&legacy)|next;
    for (U32 j=0;j<4;++j) {
        if (next&(1u<<j)) {
            s.frame[j]=incoming[s.port[j]];
            input.joySonyPid[j]=prompt(s.frame[j].model);
        } else input.joySonyPid[j]=s.product[j];
    }
}
inline void send(U32 slot,U32 seat,U32 motors,U32 pulse) {
    auto& s=state();
    if (!s.call || !has(slot)) return;
    const U32 j=slot-6;
    Output out{s.frame[j].instance,seat,motors,pulse};
    s.call(Write,s.port[j],&out);
}
}
#endif
