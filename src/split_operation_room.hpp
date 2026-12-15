#pragma once

// Geometry measured in the 1586 x 892 capture, converted to the PC frontend's
// 853 1/3 x 480 virtual canvas. Nothing here touches in-game ScreenPlacement.
namespace operation_room {
constexpr char change[] =
    "\"play\" \"mouse_click\" ; \"close\" \"self\" ; \"open\" \"mw3_so_modes\" ; ";
constexpr char records[] = "\"play\" \"mouse_click\" ; \"open\" \"specops_barracks\" ; ";
constexpr char launchMission[] =
    "\"play\" \"mouse_click\" ; \"setdvar\" \"solo_play\" 0 ; "
    "\"setdvar\" \"ui_online_coop\" 0 ; \"setdvar\" \"specialops\" 1 ; "
    "\"setdvar\" \"so_survival\" 0 ; \"setdvar\" \"survival_chaos\" 0 ; "
    "\"close\" \"self\" ; \"exec\" \"devmap dvarstring(ui_load_so_level)\" ; ";

struct Focus {
    Byte* buttons[6];
    Byte* labels[6];
    Byte* bar;
    Byte* hint;
    Byte* summary;
    Byte* back;
    Byte* summaryLabel;
    Byte* backLabel;
    Token* hintText;
    Byte** icon;
    Rect glyph[2];
    float top,step;
    U32 rows;
};
struct State {
    FloatExpression pulse[3];
    Byte* highlighted;
    const FloatExpression* resting;
    U32 restingCount;
    float restingColor[3];
    Focus room[2],mode,pack[2],maps[2];
    Byte* packs[2];
    Byte* dlc[2];
    Byte* chaos;
    Token* ranks[3];
    const HandlerSet* back[5];
    U32 origin;
};

inline void tint(Byte* item,float r,float g,float b,float a) {
    if (!item) return;
    field<float>(item,0x50)=r;
    field<float>(item,0x54)=g;
    field<float>(item,0x58)=b;
    field<float>(item,0x5c)=a;
}
inline void move(Byte* item,Rect r) {
    field<Rect>(item,4)=field<Rect>(item,0x18)=r;
}

// The highlight, help string and confirm prompt follow the native focus bit.
// No second selection index or independent event loop.
void refresh(Focus& f,bool offlineHint=false) {
    if (!f.icon) return;
    U32 row=f.rows;
    for (U32 i=0;i<f.rows;++i)
        if (f.buttons[i] && (field<U32>(f.buttons[i],0x48)&2u)) { row=i; break; }
    const bool footer=row==f.rows || (f.summary && (field<U32>(f.summary,0x48)&2u)) ||
                      (f.back && (field<U32>(f.back,0x48)&2u));
    if (f.bar) {
        auto r=field<Rect>(f.bar,0x18);
        if (footer) r.y=-600;
        else {
            const auto& hit=field<Rect>(f.buttons[row],0x18);
            r.y=hit.y+(hit.height-r.height)*.5f;
        }
        move(f.bar,r);
    }
    for (U32 i=0;i<2;++i) {
        Rect r=f.glyph[i];
        if (footer) r.y=-600;
        else {
            const auto& hit=field<Rect>(f.buttons[row],0x18);
            const auto& first=field<Rect>(f.buttons[0],0x18);
            r.y+=hit.y-first.y;
        }
        move(f.icon[i],r);
    }
    if (f.hintText) {
        const char* tips[]={tr("Start the operation."),tr("Change the operation."),"",
            tr("Choose the difficulty for P1."),tr("Choose the difficulty for P2."),
            tr("View your stats.")};
        const char* tip=offlineHint ? tr("Friends are unavailable offline.") : footer ? "" : tips[row];
        if (f.hintText->data!=reinterpret_cast<U32>(tip)) {
            f.hintText->data=reinterpret_cast<U32>(tip);
            if (f.hint) field<Rect>(f.hint,0xa4)={};
        }
    }
}

struct Page {
    MenuStorage& s;
    Byte* menu;
    const Byte* quad;
    const Byte* font;
    JoinList list;
    bool good;

    Page(MenuStorage& storage,Byte* page,const Byte* solid,const Byte* label)
        :s(storage),menu(page),quad(solid),font(label),
         list{reserve<Byte*>(s,JoinList::limit*sizeof(Byte*)),0},good(list.items!=nullptr) {}
    Byte* add(const Byte* tpl,Rect r) {
        if (!tpl || !good) {good=false;return nullptr;}
        auto* i=placeVisual(s,menu,tpl,r);
        if (!list.add(i)) {good=false;return nullptr;}
        field<U32>(i,0x48)&=~3u;
        return i;
    }
    Byte* text(const char* str,Rect r,float size,U32 align=10,U32 type=3) {
        auto* i=add(font,r);
        if (!i) return nullptr;
        if (str && !setLabel(s,i,str)) good=false;
        field<U32>(i,itemTextAlignment)=align;
        field<U32>(i,0xc4)=type;
        field<float>(i,0xd4)=size;
        field<float>(i,0xcc)=field<float>(i,0xd0)=0;
        field<U32>(i,0xd8)=0;
        tint(i,1,1,1,1);
        return i;
    }
    Byte* fill(Rect r,float l,float alpha) {
        auto* i=add(quad,r);
        tint(i,l,l,l,alpha);
        return i;
    }
    Byte* action(const Byte* tpl,Rect r,const HandlerSet* a) {
        auto* i=add(tpl,r);
        if (!i || !a) {good=false;return nullptr;}
        field<const HandlerSet*>(i,itemAction)=a;
        tint(i,0,0,0,0);
        return i;
    }
    void prompt(float x,float y,U32 key,Focus* f=nullptr) {
        const U32 n=list.count;
        if (!good || !faceButton(s,menu,list,quad,font,y,key,false,false)) {good=false;return;}
        for (U32 j=0;j<2;++j) {
            auto* i=list.items[n+j];
            Rect r=field<Rect>(i,0x18);
            r.x+=x-45;
            move(i,r);
            if (f) f->glyph[j]=r;
        }
        if (f) f->icon=list.items+n;
    }
    void backdrop(const Byte* const* root) {
        for (U32 i=0;i<4;++i) {
            auto* part=reserve<Byte>(s,itemSize);
            if (!part || !list.add(part)) {good=false;return;}
            copyBytes(part,root[i],itemSize);
            field<Byte*>(part,itemParent)=menu;
        }
    }
    Byte* finish() {
        if (!good) return nullptr;
        field<Byte**>(menu,menuItems)=list.items;
        field<U32>(menu,menuItemCount)=list.count;
        return menu;
    }
};

Byte* shell(MenuStorage& s,const Byte* source,const char* name,const HandlerSet* back,bool full=true) {
    if (!source || !field<const Byte*>(source,0) || !back) return nullptr;
    auto* menu=reserve<Byte>(s,menuSize);
    auto* data=reserve<Byte>(s,menuDataSize);
    auto* open=appendScript(s,"\"focusfirst\" ; ");
    if (!menu || !data || !open) return nullptr;
    copyBytes(menu,source,menuSize);
    copyBytes(data,field<const Byte*>(source,0),menuDataSize);
    field<const char*>(menu,4)=name;
    field<Byte*>(menu,0)=data;
    field<U32>(data,0x68)=~0u;
    field<U32>(data,0)=full;
    field<Rect>(menu,8)={0,0,640,480,0,0};
    field<U32>(menu,0x48)&=~0x07000000u;
    for (U32 off=0x4c;off<=0x58;off+=4) field<const Statement*>(data,off)=nullptr;
    field<const HandlerSet*>(data,menuOnOpen)=open;
    field<const HandlerSet*>(data,menuOnClose)=nullptr;
    field<const HandlerSet*>(data,menuOnRequestClose)=nullptr;
    field<const HandlerSet*>(data,menuOnEscape)=back;
    field<const void*>(data,menuKeyHandlers)=nullptr;
    return menu;
}

void name(Page& page,const Byte* const* root,U32 seat,Rect r,bool right) {
    auto* label=page.text(seat ? page.s.guestNameText : nullptr,r,right ? .34f : .38f,right ? 10 : 8);
    if (!label) return;
    if (!seat) field<const Statement*>(label,itemTextExpression)=field<const Statement*>(root[66],itemTextExpression);
    if (!right) tint(label,0.98f,0.79f,0.38f,1);
}

void players(Page& page,const Byte* const* root,U32 index) {
    auto& s=page.s;
    for (U32 seat=0;seat<2;++seat) {
        float y=-170+seat*20.0f;
        page.fill({111,y,252,17,2,2},0,0.54f);
        name(page,root,seat,{130,y-1,149,19,2,2},false);
        auto* icon=page.add(root[72],{285,y-1,19,19,2,2});
        auto* rank=page.text(nullptr,{310,y-1,46,19,2,2},.37f,8);
        if (!icon || !rank) return;
        if (seat) {
            field<const Byte*>(icon,itemMaterial)=nullptr;
            field<const Statement*>(icon,itemMaterialExpression)=field<const Statement*>(root[74],itemMaterialExpression);
            s.front->ranks[index]=setLabel(s,icon,"rank_so_pvt1",itemMaterialExpression);
            if (!s.front->ranks[index] || !setLabel(s,rank,s.rankText)) page.good=false;
        } else {
            field<const Statement*>(rank,itemTextExpression)=field<const Statement*>(root[73],itemTextExpression);
        }
    }
}

void footer(Page& p,Focus* f) {
    auto* summary=p.text(tr("Game Summary"),{76,183,123,21,2,2},.36f);
    // Back/View is the summary shortcut. Friends is unavailable offline.
    const U32 view=p.list.count;
    p.fill({203,184,20,20,2,2},1.f,.95f);
    p.text("<",{205,185,16,17,2,2},.27f,9,9);
    if (!p.good || !prompts::add(p.s,p.list.items+view,1,4,false)) {p.good=false;return;}
    tint(p.text(tr("Friends"),{223,183,53,21,2,2},.34f),1,1,1,.55f);
    const U32 first=p.list.count;
    p.prompt(289,194,3);
    for (U32 i=first;i<p.list.count;++i) field<float>(p.list.items[i],0x5c)=.55f;
    auto* back=p.text(tr("Back"),{301,183,38,21,2,2},.34f);
    if (f) { f->summaryLabel=summary; f->backLabel=back; }
    p.prompt(351,194,1);
}

void footerActions(Page& p,Focus& f,const Byte* const* src,const HandlerSet* back) {
    f.summary=p.action(src[177],{76,182,146,23,2,2},appendScript(p.s,"\"open\" \"popup_summary_so_ss\" ; "));
    f.back=p.action(src[185],{300,182,62,23,2,2},back);
}

void frame(Page& p,const Byte* const* root,const Byte* const* src,U32 which) {
    p.backdrop(root);
    p.fill({-427,-240,302,480,2,2},0,0.49f);
    p.add(src[7],{-125,-240,13,480,2,2});
    p.fill({-125,-240,.55f,480,2,2},.75f,.30f);
    p.text(tr("SPLIT SCREEN"),{-423,-202,273,27,2,2},.50f,10,9);
    p.add(src[18],{-427,-175,302,5.3f,2,2});
    p.fill({-371,-51,246,.6f,2,2},.80f,.51f);
    players(p,root,which);
    footer(p,which<2 ? &p.s.front->room[which] : nullptr);
}

// Stock maps can have several mutually exclusive buttons per line. Track
// the actual focused rectangle so rank locks and pagination stay native.
void mapFocus(Focus& f,Byte* menu) {
    auto** list=field<Byte**>(menu,menuItems);
    float y=-600;
    for (U32 i=0;i<f.rows;++i) {
        auto* item=list[i];
        const auto& r=field<Rect>(item,0x18);
        if (r.horizontal==1 && r.vertical==1 && r.width>300 &&
            (field<U32>(item,0x48)&2u) && field<const HandlerSet*>(item,itemAction)) {
            y=r.y+r.height*.5f;
            break;
        }
    }
    for (U32 j=0;j<2;++j) {
        Rect r=f.glyph[j];
        r.horizontal=r.vertical=1;
        r.y+=y;
        move(f.icon[j],r);
    }
}

bool mapControls(MenuStorage& s,Byte* menu,bool mission,const Byte* text,const Byte* native,
                 const Byte* barracks,const HandlerSet* back) {
    if (!menu || !text || !native || !barracks) return false;
    Page p{s,menu,field<const Byte* const*>(barracks,menuItems)[103],field<const Byte* const*>(text,menuItems)[11]};
    // Replace only the three PC footer groups in the validated base templates.
    const U32 start=mission ? 177 : 110;
    auto** list=field<Byte**>(menu,menuItems);
    if (!p.good) return false;
    for (U32 i=0;i<field<U32>(menu,menuItemCount);++i) {
        if (i>=start && i<start+14) {
            const auto& r=field<Rect>(list[i],0x18);
            if (r.horizontal!=3 || r.vertical!=3) return false;
        } else if (!p.list.add(list[i])) return false;
    }
    auto& f=s.front->maps[mission];
    f.rows=p.list.count;
    p.prompt(225,0,0,&f);
    if (f.icon) {
        // Leave a gutter on both sides of the 20-unit active row.
        auto& glyph=f.glyph[0];
        glyph.x+=2; glyph.y+=2; glyph.width=glyph.height=16;
    }
    footer(p,&f);
    footerActions(p,f,field<const Byte* const*>(native,menuItems),back);
    if (!p.finish()) return false;
    mapFocus(f,menu);
    return true;
}

Byte* build(MenuStorage& s,const Byte* text,const Byte* native,const Byte* barracks,
            const Byte* const* root,const HandlerSet* back,bool survival) {
    if (!native || field<U32>(native,menuItemCount)!=189 || !barracks ||
        field<U32>(barracks,menuItemCount)!=139) return nullptr;
    const auto* src=field<const Byte* const*>(native,menuItems);
    const auto* cards=field<const Byte* const*>(barracks,menuItems);
    auto* menu=shell(s,native,survival ? "mw3_so_survival_setup" : "mw3_so_mission_setup",back);
    if (!menu || !cards || !src || !src[88] || !src[91]) return nullptr;
    Page p{s,menu,cards[103],field<const Byte* const*>(text,menuItems)[11]};
    frame(p,root,src,survival ? 0 : 1);
    auto& f=s.front->room[survival ? 0 : 1];
    f.rows=6;
    f.top=-169;
    f.step=20;
    f.bar=p.add(src[29],{-427,-169,302,18,2,2});
    const char* names[]={tr("START OP"),tr("CHANGE OP"),tr("SELECT ROLE"),
                                  tr("P1 DIFFICULTY"),tr("P2 DIFFICULTY"),tr("BARRACKS")};
    const char* commands[]={survival ? launchSurvival : launchMission,change,nullptr,
                         survival ? nullptr : openDifficultyP1,survival ? nullptr : openDifficultyP2,records};
    constexpr U32 source[]={31,37,0,57,67,78};
    for (U32 i=0;i<6;++i) {
        float y=-170+i*20.0f;
        if (commands[i]) f.buttons[i]=p.action(src[source[i]],{-427,y,302,20,2,2},appendScript(s,commands[i]));
        f.labels[i]=p.text(names[i],{-425,y,275,20,2,2},.38f);
        if (!commands[i]) tint(f.labels[i],1,1,1,.28f);
    }
    p.prompt(-136,-160,0,&f);
    f.hint=p.text(" ",{-410,-50,260,20,2,2},.36f);
    if (!f.hint || !p.good) return nullptr;
    f.hintText=const_cast<Token*>(field<const Statement*>(f.hint,itemTextExpression)->tokens)+1;
    p.add(src[88],{-427,8,302,113.33f,2,2});
    p.add(src[89],{-285,8,160,113.33f,2,2});
    p.add(src[90],{-365,8,240,113.33f,2,2});
    auto* caption=p.add(src[91],{-394,21,244,17,2,2});
    if (!caption) return nullptr;
    field<U32>(caption,itemTextAlignment)=10;
    name(p,root,0,{-386,39,236,17,2,2},true);
    name(p,root,1,{-386,75,236,17,2,2},true);
    footerActions(p,f,src,back);
    refresh(f);
    return p.finish();
}
}
