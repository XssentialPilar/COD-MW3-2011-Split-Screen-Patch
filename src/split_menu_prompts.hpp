#pragma once

namespace prompts {
struct Group {
    Byte** parts;
    U32 strips; // one material item precedes the text fallback
    U32 key;
    bool guest,column;
    Token* token;
    const char* controller;
    float size;
};
struct State {
    Group groups[32];
    U32 count,previousGesture,previousKeys,host,waiting,displayed;
    float mouseX,mouseY;
    bool initialized,initializedShared;
};

// All variants reuse the original UI items and their hit targets. The moving
// confirm glyph can follow the native focus without rebuilding a menu.
void display(const Group& g,pad_icons::Family family) {
    const bool pad=family!=pad_icons::pc;
    const char* host[]={tr("ENTER"),"ESC","[X]","[Y]","G"};
    const char* guest[]={"TAB",tr("BACKSPACE"),"F2","F3"};
    auto* label=g.parts[g.strips];
    auto* tile=g.parts[0];
    auto* material=pad ? pad_icons::material(pad_icons::tile(family,g.key)) : nullptr;
    auto& visual=field<U32>(tile,0x48);
    auto& text=field<U32>(label,0x48);
    if (material) {
        if (g.key==4) {
            // Share/Create includes its caption and needs a wider box.
            Rect bounds=family>=pad_icons::ds4 ? Rect{200,181,26,26,2,2} : Rect{203,184,20,20,2,2};
            field<Rect>(tile,4)=field<Rect>(tile,0x18)=bounds;
        }
        field<Byte*>(tile,itemMaterial)=material;
        for (U32 c=0;c<3;++c) field<float>(tile,0x50+c*4)=1.f;
        visual|=4u;
        text&=~4u;
    } else {
        visual&=~4u;
        text|=4u;
    }
    const char* fallback=g.controller;
    if (family>=pad_icons::ds3) {
        constexpr const char* sony[]={"X","O","SQ","TRI"};
        fallback=g.key<4 ? sony[g.key] : family==pad_icons::ds3 ? "SEL" :
                 family==pad_icons::ds4 ? "SHARE" : "CREATE";
    }
    g.token->data=reinterpret_cast<U32>(pad ? fallback : g.guest ? guest[g.key] : host[g.key]);
    if (g.column) {
        // Both player blocks end at x=28. Leave the same 9-unit gutter for
        // every key, independent of the key name or the current resolution.
        const auto& rect=field<Rect>(tile,0x18);
        const float center=rect.y+rect.height*.5f;
        const Rect box=pad ? Rect{36,center-9,18,18,2,2} : Rect{37,center-10,86,20,2,2};
        field<Rect>(label,4)=field<Rect>(label,0x18)=box;
        field<U32>(label,itemTextAlignment)=pad ? 9 : 8;
    }
    field<Rect>(label,0xa4)={};
    field<float>(label,0xd4)=pad ? g.size : g.column ? .30f : g.key==0 && !g.guest ? .225f :
                              g.guest && g.key==1 ? .23f : .29f;
    field<float>(label,0x50)=field<float>(label,0x58)=pad ? 1.f : .12f;
}
bool add(MenuStorage& s,Byte** parts,U32 strips,U32 key,bool guest,bool column=false) {
    auto& p=*s.prompts;
    if (p.count>=32 || key>4 || (guest && key==4)) return false;
    auto* label=parts[strips];
    auto* text=field<const Statement*>(label,itemTextExpression);
    if (!text || text->count!=2 || !text->tokens) return false;
    auto* token=const_cast<Token*>(text->tokens)+1;
    auto& g=p.groups[p.count++];
    g={parts,strips,key,guest,column,token,reinterpret_cast<const char*>(token->data),field<float>(label,0xd4)};
    display(g,pad_icons::pc);
    return true;
}

using pad_icons::mask;
void update(MenuStorage& s,const Byte* context,U32 connected,U32 gesture,bool joining,bool focused,bool shared) {
    auto& p=*s.prompts;
    const U32 slot=(gesture>>16)&255u;
    const U32 guest=mask(s.joinedPad)&connected;
    const U32 host=mask(slot)&connected&~guest;
    const float x=field<float>(context,0x10),y=field<float>(context,0x14);
    const bool moved=p.initialized && (p.mouseX!=x || p.mouseY!=y);
    p.mouseX=x;
    p.mouseY=y;
    p.initialized=true;
    U32 keys=0;
    if (focused && s.getKeyState) {
        constexpr Byte vk[]={1,2,4,8,9,13,27,32,33,34,35,36,37,38,39,40,'W','A','S','D','G','X','Y',112,113,114};
        for (U32 i=0;i<sizeof(vk);++i) {
            // Joining, leaving or choosing a profile with J2's keyboard
            // shortcuts must not change J1's active display device.
            if (joining && (vk[i]==8 || vk[i]==9 || vk[i]==113 || vk[i]==114)) continue;
            if (s.getKeyState(vk[i])<0) keys|=1u<<i;
        }
    }
    const U32 prev=(p.previousGesture&0xff0000u)==(gesture&0xff0000u) ? p.previousGesture : 0;
    // J2 may navigate shared screens without claiming J1's controller.
    const U32 navigator=shared ? mask(slot)&connected : host;
    p.host&=shared ? connected : host;
    if (shared && !p.host && guest && !host && (p.displayed&2u) && !p.initializedShared)
        p.host=guest;
    p.initializedShared=shared;
    p.waiting&=joining && !s.joinedPad ? connected&~host : 0;
    if ((gesture&~prev)&0xffffu) p.host=navigator;
    const U32 arriving=((gesture&~p.previousGesture)>>24)&connected&~host;
    if (joining && !s.joinedPad && arriving) p.waiting=arriving;
    const bool hostLocked=joining && local_menu::desktop().host &&
                          local_menu::desktop().host!=s.joinedPad;
    if (!focused || (!hostLocked && (moved || (keys&~p.previousKeys)))) {
        p.host=p.waiting=0;
        if (!twoLocalClients()) *reinterpret_cast<U32*>(HOST_PAD_ACTIVE)=0;
    }
    if (hostLocked && focused) p.host=mask(local_menu::desktop().host)&connected;
    p.previousKeys=keys;
    p.previousGesture=gesture;
    const auto primary=pad_icons::family(p.host);
    const auto second=pad_icons::family(focused ? (guest ? guest : p.waiting) : 0);
    // A swap from one pad to another keeps both "pad present" bits set.
    const U32 mode=(primary ? 1u : 0u) | (second ? 2u : 0u) | (primary<<8) | (second<<12);
    if (!pad_icons::prepare() && mode==p.displayed) return;
    for (U32 i=0;i<p.count;++i) {
        const auto& g=p.groups[i];
        display(g,g.guest ? second : primary);
    }
    p.displayed=mode;
}
}
