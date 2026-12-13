#pragma once

// Native frontend only. The three immutable lists share persistent windows.
// A held confirm can only switch lists once, never join and start together.
bool buildRegistrationActions(MenuStorage& s,const Byte* source) {
    // Keep the 8 KiB preview off the native UI thread's stack.
    s.guestPreview=reserve<Byte>(s,0x2100);
    if (!s.guestPreview) return false;
    s.hostProfile=appendScript(s,"\"open\" \"mw3_so_host\" ; ");
    s.hostDevice=appendScript(s,"\"open\" \"mw3_so_device\" ; ");
    s.guestProfile=appendScript(s,"\"open\" \"mw3_so_guest\" ; ");
    s.guestDevice=appendScript(s,"\"open\" \"mw3_so_guest_device\" ; ");
    s.closePanel=appendScript(s,closeSelf);
    s.joinEvent[0]=createSentinelMenu(s,source,"mw3_so_take_seat");
    s.joinEvent[1]=createSentinelMenu(s,source,"mw3_so_release_seat");
    s.joinEvent[2]=createSentinelMenu(s,source,"mw3_so_guest_next");
    const auto* next=appendScript(s,"\"open\" \"mw3_so_guest_next\" ; ");
    const auto* accept=appendScript(s,actUseScript);
    s.guestSelect=cloneTextPanel(s,source,"mw3_so_guest","PERFIL DE INICIO DE SESI\xD3N",
        "Invitado 2","Cambiar perfil",accept,next,s.closePanel);
    // IW5 PC has a single local storage root. Never redirect or move saves.
    s.devicePanel=cloneTextPanel(s,source,"mw3_so_device","ELEGIR DISPOSITIVO DE GUARDADO",
        "Este equipo  /  players2","Volver",s.closePanel,s.closePanel,s.closePanel);
    s.guestDevicePanel=cloneTextPanel(s,source,"mw3_so_guest_device","GUARDADO DEL JUGADOR 2",
        "Este equipo  /  mw3ss_profiles (.j2)","Volver",s.closePanel,s.closePanel,s.closePanel);
    if (!s.guestDevice || !s.guestDevicePanel) return false;
    if (!s.guestSelect || !s.devicePanel || !next || !accept || !s.hostProfile ||
        !s.hostDevice || !s.guestProfile || !s.closePanel) return false;
    for (auto* event:s.joinEvent) if (!event) return false;
    const auto* label=field<Byte**>(s.guestSelect,menuItems)[11];
    s.guestChoiceLabel=const_cast<Token*>(field<const Statement*>(label,itemTextExpression)->tokens)+1;
    appendText(s.guestNameText,"INVITADO 2");
    appendText(s.rankText,"1");
    return true;
}

struct JoinList {
    static constexpr U32 limit=256;
    Byte** items;
    U32 count;
    bool add(Byte* item) {
        if (!item || count>=limit) return false;
        items[count++]=item;
        return true;
    }
};

// One square, with the same center and hit area as the keyboard label.
bool faceButton(MenuStorage& s,Byte* menu,JoinList& list,const Byte* quad,
                const Byte* font,float y,U32 button,bool guest=false,bool registration=true) {
    const U32 first=list.count;
    constexpr const char* keys[4]={"A","B","X","Y"};
    auto* tile=placeVisual(s,menu,quad,{35,y-10,20,20,2,2});
    if (!list.add(tile)) return false;
    field<const Statement*>(tile,itemMaterialExpression)=nullptr;
    field<float>(tile,0x5c)=1;
    auto* letter=signInLabel(s,menu,font,{36,y-9,18,18,2,2},keys[button],0.30f);
    if (!list.add(letter)) return false;
    field<U32>(letter,itemTextAlignment)=9;
    field<U32>(letter,0xc4)=9;
    field<U32>(letter,0xd8)=9;
    return prompts::add(s,list.items+first,1,button,guest,registration);
}

GuestDisplay buildRegistration(MenuStorage& s,Byte* menu,const Byte* const* root,
                               const Byte* const* cards) {
    auto** src=field<Byte**>(menu,menuItems);
    auto* title=src[9];
    auto* button=src[10];
    auto* label=src[11];
    JoinList first{reserve<Byte*>(s,JoinList::limit*4),0}, both{reserve<Byte*>(s,JoinList::limit*4),0};
    if (!first.items || !both.items) return {};
    for (U32 i=0;i<4;++i) if (!first.add(src[i])) return {};
    // Frame centre is (0,0). Keep the title at the safe left edge.
    placeItem(title,{0,-208,440,30,1,2});
    field<U32>(title,itemTextAlignment)=8;
    field<float>(title,0xd4)=0.52f;
    if (!setLabel(s,title,"INICIAR PANTALLA DIVIDIDA")) return {};
    if (!first.add(signInRule(s,menu,cards[103],{0,-179,254,0.8f,1,2},0.34f)) ||
        !first.add(signInRule(s,menu,cards[103],{-210,0,210,0.65f,2,2},0.18f)) ||
        !first.add(signInRule(s,menu,cards[103],{0,0,210,0.65f,2,2},0.18f))) return {};
    auto row=[&](JoinList& dest,const char* text,float y,float right=28.0f)->Byte* {
        auto* item=signInLabel(s,menu,label,{right-240,y-10,240,20,2,2},text,0.432f);
        if (!dest.add(item)) return nullptr;
        field<U32>(item,itemTextAlignment)=10;
        field<U32>(item,0xd8)=0;
        return item;
    };
    auto action=[&](JoinList& dest,const char* name,float y,const HandlerSet* handler)->bool {
        auto* item=placeVisual(s,menu,button,{-172,y-10,229,20,2,2});
        if (!dest.add(item) || !handler) return false;
        field<const char*>(item,0)=name;
        field<const HandlerSet*>(item,itemAction)=handler;
        return true;
    };
    // Keep physical indices 9,10,11,12,13 for the native focus template.
    if (!action(first,"join_host_profile",-49,s.hostProfile) ||
        !action(first,"join_host_device",-27,s.hostDevice) || !first.add(title)) return {};
    placeItem(button,{-110,-103,167,20,2,2});
    placeItem(src[12],{-130,-81,187,20,2,2});
    if (!first.add(button) || !row(first,"Esperando a m\xE1s jugadores",-93,53) ||
        !first.add(src[12]) || !row(first,"Abandonar partida",-71) ||
        !row(first,"Cambiar perfil",-49) || !row(first,"Elegir dispositivo de guardado",-27)) return {};
    if (!appendProfileCard(s,menu,first.items,first.count,cards,root,-140,-159,false,label)) return {};
    // Keep Enter on Continue, ahead of the additional mouse targets.
    for (U32 i=7;i<=8;++i) {
        auto* extra=first.items[i];
        first.items[i]=first.items[i+9];
        first.items[i+9]=extra;
    }
    for (U32 i=1;i<4;++i)
        if (!faceButton(s,menu,first,cards[103],label,-93.0f+22*i,i)) return {};
    for (U32 i=0;i<first.count;++i) if (!both.add(first.items[i])) return {};
    if (!row(both,"Continuar",-93)) return {};
    both.items[11]=both.items[--both.count];
    if (!faceButton(s,menu,both,cards[103],label,-93,0)) return {};
    if (!action(first,"join_guest",93,appendScript(s,"\"open\" \"mw3_so_take_seat\" ; ")) ||
        !row(first,"Unirse a partida",93) || !faceButton(s,menu,first,cards[103],label,93,0,true)) return {};
    if (!appendProfileCard(s,menu,both.items,both.count,cards,root,-140,27,true,label)) return {};
    if (!action(both,"join_guest_continue",93,appendScript(s,openModes))) return {};
    s.guestContinue=both.items[both.count-1];
    if (
        !action(both,"join_guest_leave",115,appendScript(s,"\"open\" \"mw3_so_release_seat\" ; ")) ||
        !action(both,"join_guest_profile",137,s.guestProfile) ||
        !row(both,"Continuar",93) || !row(both,"Abandonar partida",115)) return {};
    for (U32 i=0;i<3;++i)
        if (!faceButton(s,menu,both,cards[103],label,93.0f+22*i,i,true)) return {};
    JoinList saved{reserve<Byte*>(s,JoinList::limit*4),0};
    if (!saved.items) return {};
    for (U32 i=0;i<both.count;++i) if (!saved.add(both.items[i])) return {};
    if (!row(saved,"Cambiar perfil",137) ||
        !action(saved,"join_guest_device",159,s.guestDevice) ||
        !row(saved,"Elegir dispositivo de guardado",159) ||
        !faceButton(s,menu,saved,cards[103],label,159,3,true)) return {};
    s.registeredItems=saved.items;
    s.registeredCount=saved.count;
    if (!row(both,"Perfil de inicio de sesi\xF3n",137)) return {};
    auto* hint=row(both,"Inicia sesi\xF3n para guardar tus progresos.",159,53);
    if (!hint) return {};
    field<float>(hint,0x5C)=0.72f;
    field<float>(hint,0xD4)=0.35f;
    field<Byte**>(menu,menuItems)=first.items;
    field<U32>(menu,menuItemCount)=first.count;
    return {menu,first.items,both.items,first.count,both.count};
}
