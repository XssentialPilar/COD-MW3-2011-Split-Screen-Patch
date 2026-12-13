#pragma once

// One full-screen pause stack on PC. The physical UI slot stays zero.
// Latch the logical requester once, independently of later navigation.
namespace local_pause {
struct State { U32 seat,painting; };
inline State& state() {
    // Reserved after armory navigation (+10..+1b), before profile data (+100).
    static_assert(0x20+sizeof(State)<=0x100);
    return *reinterpret_cast<State*>(SPLIT_MENU_OWNER+0x20);
}
inline U32& request() { return *reinterpret_cast<U32*>(GUEST_INPUT_STATE_ADDRESS+SPLIT_PAUSE_REQUEST); }
inline U32& visible() { return *reinterpret_cast<U32*>(GUEST_INPUT_STATE_ADDRESS+SPLIT_PAUSE_REQUEST+8); }
inline void release() {
    state().seat=0;
    request()=0;
    visible()=0;
}
inline void begin() {
    auto& pause=state();
    if (pause.seat || !twoLocalClients()) return;
    const U32 slot=request();
    bool guest=slot>=1 && slot<=9;
    if (guest) {
        using Clock=U32 (__attribute__((stdcall)) *)();
        const auto clock=*reinterpret_cast<Clock*>(GUEST_INPUT_STATE_ADDRESS+108);
        const U32 now=clock ? clock() : *reinterpret_cast<const U32*>(0x1CE2308);
        const U32 start=*reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS+SPLIT_PAUSE_REQUEST+4);
        guest=now-start<1000u;
    }
    if (!guest) release();
    pause.seat=guest ? 2 : 1;
    visible()=guest;
}
void sync(const Byte* context,U32 count) {
    if (!twoLocalClients() || count>16) {
        if (state().seat || request()) release();
        return;
    }
    if (!count) {
        // A queued Escape may still be waiting for its first UI frame.
        if (state().seat) release();
        return;
    }
    for (U32 j=0;j<count;++j) {
        const auto* m=field<const Byte*>(context,menuStack+4*j);
        if (m && textEquals(field<const char*>(m,4),"pausedmenu")) {
            begin();
            return;
        }
    }
    // Some settings pages temporarily replace the root. Keep their owner
    // while the global UI still holds input. A store is never a pause child.
    if (state().seat && (!(armory::keys()&16u) || local_menu::owner())) release();
}
}
