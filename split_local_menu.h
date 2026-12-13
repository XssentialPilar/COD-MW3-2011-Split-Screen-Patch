#pragma once

// Offset reserved after MenuStorage. The render pass and the input adapters
// read this on the main thread. Bit 0 = host shop, bit 1 = guest shop.
#define SPLIT_MENU_OFFSET 0xE0200
#define SPLIT_ARMORY_OFFSET (SPLIT_MENU_OFFSET + 0x4300)
#define SPLIT_MENU_GESTURE 236
#define SPLIT_PAUSE_REQUEST 216
#if MENU_DATA_ADDRESS
#define SPLIT_MENU_OWNER (MENU_DATA_ADDRESS + SPLIT_MENU_OFFSET)
#define CAMPAIGN_STATE (SPLIT_MENU_OWNER + 0x30)
#define CAMPAIGN_PLAYING (CAMPAIGN_STATE + 4)
#define PAD_FEEDBACK (SPLIT_MENU_OWNER + 0xa0)
#define HOST_PAD_ACTIVE (SPLIT_MENU_OWNER + 0xe8)
#define SPLIT_PC_STATE (MENU_DATA_ADDRESS + SPLIT_ARMORY_OFFSET + 0x207200)
#define SPLIT_PERSONAL (MENU_DATA_ADDRESS + SPLIT_ARMORY_OFFSET + 0x216000)
#define GUEST_ALIAS (SPLIT_PERSONAL + 16)
#endif

#ifndef __ASSEMBLER__
namespace local_menu {
#if MENU_DATA_ADDRESS
// Shared by the renderer, the two command producers and the front end.
struct Personal {
    unsigned sensitivity[2],body,editingButtons;
    char alias[24];
    unsigned menuButtons,sticksLoaded,sticksLocked,sticksError;
    struct { unsigned stance,changed,last; } compass[2];
};
static_assert(sizeof(Personal)<=0x100);
inline Personal& personal() { return *reinterpret_cast<Personal*>(SPLIT_PERSONAL); }
inline unsigned level(unsigned seat) {
    unsigned n=personal().sensitivity[seat];
    return n>=1 && n<=10 ? n : 5;
}
inline float lookScale(unsigned seat) {
    return .25f+.15f*level(seat);
}
#endif
// sv_client[1] is idle during solo play, even when sv_client[0] is active.
inline bool playing(unsigned seat) {
    return *reinterpret_cast<const unsigned*>(seat ? 0x1e02b0c : 0x1dfec94)==4;
}
#if MENU_DATA_ADDRESS
// The first two floats are the angles immediately before IW5 samples the
// physical mouse. Never copy an absolute camera, inventory or player state.
struct Desktop {
    float pitch,yaw;
    unsigned host,stamp,buttons,cycle;
    float deltaPitch,deltaYaw;
    signed char forward,right;
    unsigned valid;
    unsigned short previousMenu[8]; // Edge history for each physical port.
};
inline Desktop& desktop() { return *reinterpret_cast<Desktop*>(SPLIT_PC_STATE); }
inline bool guestPC() {
    return desktop().host && *reinterpret_cast<const unsigned*>(MENU_DATA_ADDRESS+40)==5 &&
        *reinterpret_cast<const unsigned*>(0x9310f0)==2 && !*reinterpret_cast<const unsigned char*>(0xa98aac) &&
        *reinterpret_cast<const unsigned*>(0x1e02b0c)==4;
}
#if INPUT_CONTEXT
inline void action(unsigned seat,unsigned index,bool down) {
    if (seat) {
        const unsigned args[]={1,index};
        reinterpret_cast<unsigned(*)(unsigned,const unsigned*)>(INPUT_CONTEXT)(down ? 24 : 25,args);
    } else reinterpret_cast<void(*)(unsigned,unsigned)>(down ? 0x410ad0 : 0x44ec40)(0,index);
}
#endif
#endif
inline unsigned owner() {
#if MENU_DATA_ADDRESS
    return *reinterpret_cast<const unsigned*>(SPLIT_MENU_OWNER);
#else
    return 0;
#endif
}
inline bool blocksInput(unsigned seat, bool globalUI) {
    const auto tag = owner();
    return tag && seat<2 ? (tag & (1u<<seat)) != 0 : globalUI;
}
}
#endif
