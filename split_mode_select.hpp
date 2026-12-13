#pragma once
namespace operation_room {
// Retain the game's own availability check and unavailable-content action.
// Only the existing success arm is redirected to the local map list.
const HandlerSet* chaosRoute(MenuStorage& s,const Byte* button) {
    const auto* route=field<const HandlerSet*>(button,itemAction);
    if (!route || route->count!=3 || !route->handlers || !route->handlers[1] ||
        route->handlers[1]->type!=1 || !route->handlers[2] || route->handlers[2]->type!=2) return nullptr;
    const auto* success=appendScript(s,"\"close\" \"mw3_so_modes\" ; \"open\" \"mw3_so_chaos\" ; ");
    auto* branch=reserve<Handler>(s);
    auto* result=reserve<HandlerSet>(s);
    auto** steps=reserve<const Handler*>(s,3*sizeof(Handler*));
    if (!success || !branch || !result || !steps) return nullptr;
    *branch={success,2};
    steps[0]=route->handlers[0]; steps[1]=route->handlers[1]; steps[2]=branch;
    *result={3,steps};
    return result;
}

Byte* modes(MenuStorage& s,const Byte* source,const Byte* native,const Byte* text,
            const Byte* barracks,const Byte* const* root,const HandlerSet* back) {
    if (!source || field<U32>(source,menuItemCount)!=24 || !native || !barracks) return nullptr;
    const auto* tpl=field<const Byte* const*>(source,menuItems);
    const auto* src=field<const Byte* const*>(native,menuItems);
    auto* menu=shell(s,source,"mw3_so_modes",back);
    if (!menu || !tpl || !src || !tpl[9]) return nullptr;
    Page p{s,menu,field<const Byte* const*>(barracks,menuItems)[103],field<const Byte* const*>(text,menuItems)[11]};
    frame(p,root,src,2);
    p.text("INICIAR OPERACI\xD3N",{-425,-170,275,20,2,2},.38f);
    name(p,root,0,{-386,39,236,17,2,2},true);
    name(p,root,1,{-386,75,236,17,2,2},true);
    p.fill({-640,-480,1280,960,2,2},0,.89f);
    tint(p.fill({-230,-148,460,296,2,2},0,1),.09f,.11f,.10f,1);
    p.text("ELEGIR MODO DE JUEGO",{-230,-148,460,23,2,2},.33f,9,9);
    auto& f=s.front->mode;
    f.rows=3;
    f.step=88;
    const HandlerSet* actions[]={
        appendScript(s,"\"play\" \"mouse_click\" ; \"open\" \"mw3_so_pack_survival\" ; "),
        appendScript(s,"\"play\" \"mouse_click\" ; \"open\" \"mw3_so_pack_missions\" ; "),
        chaosRoute(s,tpl[9])};
    constexpr const char* labels[]={"SUPERVIVENCIA","MISIONES","CAOS"};
    for (U32 i=0;i<3;++i) {
        const float y=-124+i*88.0f;
        f.buttons[i]=p.action(tpl[5+2*i],{-230,y,460,88,2,2},actions[i]);
        for (U32 j=0;j<2;++j) {
            const auto* layer=tpl[11+2*i+j];
            auto* art=p.add(layer,{-230,y,460,88,2,2});
            if (!art) return nullptr;
            // Mode focus sets popup_modechoice_focus in the native handler.
            field<const Statement*>(art,itemVisibleExpression)=field<const Statement*>(layer,itemVisibleExpression);
        }
        p.add(tpl[3],{-230,y-1,460,8,2,2});
        f.labels[i]=p.text(labels[i],{-222,y+63,420,23,2,2},.37f,8,9);
        tint(f.labels[i],.5f,.5f,.5f,1);
    }
    tint(p.fill({-230,142,460,6,2,2},0,1),.27f,.32f,.23f,1);
    p.prompt(206,-54,0,&f);
    refresh(f);
    return p.finish();
}

Byte* pack(MenuStorage& s,const Byte* source,const Byte* text,const Byte* barracks,bool mission) {
    if (!source || field<U32>(source,menuItemCount)!=14) return nullptr;
    const auto* tpl=field<const Byte* const*>(source,menuItems);
    auto* menu=shell(s,source,mission ? "mw3_so_pack_missions" : "mw3_so_pack_survival",s.closePanel,false);
    if (!menu || !tpl) return nullptr;
    Page p{s,menu,field<const Byte* const*>(barracks,menuItems)[103],field<const Byte* const*>(text,menuItems)[11]};
    p.fill({-640,-480,1280,960,2,2},0,.87f);
    tint(p.fill({-130,-36,260,72,2,2},0,1),.14f,.16f,.15f,1);
    p.fill({-130,-36,260,23,2,2},.07f,1);
    p.text("ELEGIR CONTENIDO",{-122,-36,242,22,2,2},.33f,8,9);
    auto& f=s.front->pack[mission];
    f.rows=2;
    f.step=23;
    f.top=-13;
    f.bar=p.add(tpl[8],{-130,-13,260,21,2,2});
    const char* disk=mission ? openMissions : openSurvival;
    const char* dlc=mission ?
        "\"play\" \"mouse_click\" ; \"close\" \"self\" ; \"close\" \"mw3_so_modes\" ; \"open\" \"mw3_so_dlc_missions\" ; " :
        "\"play\" \"mouse_click\" ; \"close\" \"self\" ; \"close\" \"mw3_so_modes\" ; \"open\" \"mw3_so_dlc_survival\" ; ";
    for (U32 j=0;j<2;++j) {
        const float y=-13+j*23.0f;
        f.buttons[j]=p.action(tpl[10+2*j],{-130,y,260,21,2,2},appendScript(s,j ? dlc : disk));
        f.labels[j]=p.text(j ? "CONTENIDO DESCARGABLE" : "CONTENIDO DEL DISCO",{-122,y,224,21,2,2},.37f,8);
    }
    tint(p.fill({-130,33,260,3,2,2},0,1),.27f,.32f,.23f,1);
    p.prompt(118,-2,0,&f);
    refresh(f);
    return p.finish();
}

// IW5's DLC feeder owns the installed-content list and computes the selected
// map in p_mapname_temp. Keep the store/locked branches and map assignment.
// Replace only the final solo difficulty dispatch in our private listbox.
const HandlerSet* dlcRoute(MenuStorage& s,const HandlerSet* h,bool mission,U32 depth=0) {
    if (!h || !h->handlers || !h->count || h->count>32) return nullptr;
    if (depth==3) {
        if (h->count!=5 || !h->handlers[1] || h->handlers[1]->type!=6 ||
            !textEquals(static_cast<const LocalAssignment*>(h->handlers[1]->data)->name,"p_mapname_temp"))
            return nullptr;
        HandlerSet prefix{3,h->handlers};
        return appendScript(s,mission ?
            "\"close\" \"self\" ; \"open\" \"mw3_so_mission_setup\" ; " :
            "\"close\" \"self\" ; \"open\" \"mw3_so_survival_setup\" ; ",&prefix);
    }
    const U32 index=depth==1 ? 1 : 2;
    if (index>=h->count || !h->handlers[index] || h->handlers[index]->type!=2) return nullptr;
    const auto* branch=dlcRoute(s,static_cast<const HandlerSet*>(h->handlers[index]->data),mission,depth+1);
    auto* step=reserve<Handler>(s);
    auto* result=reserve<HandlerSet>(s);
    auto** list=reserve<const Handler*>(s,h->count*sizeof(Handler*));
    if (!branch || !step || !result || !list) return nullptr;
    for (U32 j=0;j<h->count;++j) list[j]=h->handlers[j];
    *step={branch,2};
    list[index]=step;
    *result={h->count,list};
    return result;
}

bool dlcList(MenuStorage& s,Byte* item,bool mission) {
    if (field<U32>(item,itemType)!=6) return false;
    auto*& box=field<Byte*>(item,0x138);
    if (!box) return false;
    auto* clone=reserve<Byte>(s,0x1c8);
    if (!clone) return false;
    copyBytes(clone,box,0x1c8);
    auto& accept=field<const HandlerSet*>(clone,0x1a0);
    accept=dlcRoute(s,accept,mission);
    if (!accept) return false;
    box=clone;
    return true;
}
}
