#pragma once
// Dynamic controller labels at the two localizable binding lookups. The
// renderer uses physical UI client zero for both players on PC.
inline pad_icons::Family split_pad_family() {
    using namespace pad_icons;
    const auto* input=reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS);
    if (!input[184/4]) return pc;
    const auto connected=input[116/4];
    const auto active=*reinterpret_cast<const U32*>(HOST_PAD_ACTIVE);
    if (!twoLocalClients()) {
        if (*reinterpret_cast<const U32*>(0x9310f0)==1 && local_menu::playing(0)) {
            return input[192/4]==active ? family(mask(active)&connected) : pc;
        }
        const auto& s=*reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS);
        if (s.status==4 && s.prompts) return family(s.prompts->host&connected);
        return active==input[56/4] ? family(mask(active)&connected) : pc;
    }
    const auto seat=local_pause::state().seat ? local_pause::state().seat :
        armory::state().bound ? 2u : armory::view();
    if (seat!=1 && seat!=2) return pc;
    const auto slot=input[(seat==2 ? 16 : 56)/4];
    if (seat==1 && active!=slot) return pc;
    return input[(seat==2 ? 188 : 192)/4]==slot ? family(mask(slot)&connected) : pc;
}
extern "C" U32 split_hud_binding(U32 client,const char* command,char* output) {
    const auto native=reinterpret_cast<U32(*)(U32,const char*,char*)>(0x4d6da0);
    if (!command || !output) return native(client,command,output);
    // PC has just one populated binding table, even when its logical seat
    // is J2. Do not ask the empty second local-client table for key names.
    const auto family=split_pad_family();
    if (!family) {
        if (twoLocalClients() && local_menu::guestPC()) return native(0,command,output);
        const auto* input=reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS);
        if (twoLocalClients() && armory::view()==2 && input[188/4]==5 &&
            reinterpret_cast<U32(*)(const char*)>(0x5330a0)(command)==80) {
            const char label[]="NUM /";
            for (U32 i=0;i<sizeof(label);i++) output[i]=label[i];
            output[128]=0;
            return 1;
        }
        return native(client,command,output);
    }
    const bool ps=family>=pad_icons::ds3;
    const U32 key=reinterpret_cast<U32(*)(const char*)>(0x5330a0)(command);
    const char* label=nullptr;
    switch (key) {
        case 1: label=ps ? "[R2]" : "[RT]"; break;
        case 3: case 27: label=ps ? "[R3]" : "[RS]"; break;
        case 5: label=ps ? "[R1]" : "[RB]"; break;
        case 7: label=ps ? "[L1]" : "[LB]"; break;
        case 9: case 49: case 61: label=ps ? "[L3]" : "[LS]"; break;
        case 11: case 51: case 53: label=ps ? "[SQUARE]" : "^5[X]^7"; break;
        case 13: case 59: case 76: case 77: label=ps ? "[L2]" : "[LT]"; break;
        case 15: label=!ps ? "[BACK]" : family==pad_icons::ds3 ? "[SELECT]" :
                       family==pad_icons::ds4 ? "[SHARE]" : "[CREATE]"; break;
        case 17: label="[D-PAD DOWN]"; break;
        case 19: label="[D-PAD LEFT]"; break;
        case 21: label="[D-PAD RIGHT]"; break;
        case 23: case 55: case 72: case 73: case 74: case 75: label=ps ? "[CIRCLE]" : "^1[B]^7"; break;
        case 25: label=ps ? "[CROSS]" : "^2[A]^7"; break;
        case 29: label="[LS UP]"; break;
        case 31: label="[LS DOWN]"; break;
        case 33: label="[LS LEFT]"; break;
        case 35: label="[LS RIGHT]"; break;
        case 39: label="[RS LEFT]"; break;
        case 41: label="[RS RIGHT]"; break;
        case 43: label="[RS UP]"; break;
        case 45: label="[RS DOWN]"; break;
        case 65: case 67: label=family>=pad_icons::ds4 ? "[OPTIONS]" : "[START]"; break;
        case 66: case 70: label=ps ? "[TRIANGLE]" : "^3[Y]^7"; break;
        case 80: label="[D-PAD UP]"; break;
        default: return native(client,command,output);
    }
    U32 i=0;
    for (;label[i];++i) output[i]=label[i];
    output[i]=0;
    output[128]=0;
    return 1;
}
extern "C" void split_notify_key(U32 client,U32 key) {
    if (!client && local_menu::guestPC() && twoLocalClients()) client=1;
    reinterpret_cast<void(*)(U32,U32)>(0x4af140)(client,key);
}
extern "C" void split_cycle_key(U32 client,U32 direction) {
    if (!client && local_menu::guestPC() && twoLocalClients()) {
        if (!local_menu::blocksInput(1,(armory::keys()&16u)!=0))
            local_menu::desktop().cycle=direction ? 1u : 2u;
        return;
    }
    reinterpret_cast<void(*)(U32,U32)>(0x4a5f70)(client,direction);
}
extern "C" void split_action_down(U32 client,U32 index) {
    if (!client && local_menu::guestPC() && twoLocalClients()) local_menu::action(1,index,true);
    else reinterpret_cast<void(*)(U32,U32)>(0x410ad0)(client,index);
}
extern "C" void split_action_up(U32 client,U32 index) {
    if (!client && local_menu::guestPC() && twoLocalClients()) local_menu::action(1,index,false);
    else reinterpret_cast<void(*)(U32,U32)>(0x44ec40)(client,index);
}
