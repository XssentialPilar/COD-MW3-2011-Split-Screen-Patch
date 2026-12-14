#pragma once
// A separate Options page for the SP executable, shared by solo and local play.
// Never replace a stock option or register a selector with no usable alternative.
namespace languages {
constexpr U32 channels[]={interfaceText,voices,captions};
constexpr languages::Key labels[]={"Game interface","Voices","Subtitles"};
constexpr const char* ids[]={"mw3_language_ui","mw3_language_voice","mw3_language_sub"};
constexpr const char* actions[]={
    "\"open\" \"mw3_language_ui\" ; ",
    "\"open\" \"mw3_language_voice\" ; ",
    "\"open\" \"mw3_language_sub\" ; "};
// The left column draws one shared bar, shadow and button prompt. Drive the
// native row expressions on focus instead of painting a second background.
struct SidebarFocus {
    struct Value {
        Statement expression;
        Byte cache[statementSize-sizeof(Statement)];
        Token token;
        LocalAssignment assignment;
        Handler handler;
    } values[7];
    Handler sound;
    const Handler* steps[8];
    HandlerSet actions;
    const HandlerSet* make(bool playing) {
        U32 n=0;
        auto set=[&](U32 type,const char* key,U32 value) {
            auto& v=values[n];
            v.token={1,type==6 ? 2u : 0u,value};
            v.expression={1,&v.token};
            v.assignment={key,&v.expression};
            v.handler={&v.assignment,type};
            steps[n++]=&v.handler;
        };
        set(6,selection,reinterpret_cast<U32>("mw3_language_link"));
        set(4,currentRow,playing ? 6 : 7);
        set(6,"ui_buttonNavGroupName",reinterpret_cast<U32>("OPTIONS_LIST"));
        set(3,"ui_swfSelectionButtonVis",1);
        set(3,"ui_swfSelectionBarVis",1);
        set(3,"ui_swfSelectionDisabled",0);
        // The stock hint occupies this same row. Leave its text empty.
        set(6,"ui_options_hint_text",reinterpret_cast<U32>(""));
        sound={"\"play\" \"mouse_over\" ; ",0};
        steps[n++]=&sound;
        actions={n,steps};
        return &actions;
    }
};
struct Link {
    Byte* parent;
    Byte* items[96];
    Byte button[itemSize];
    pad_controls::Script open;
};
struct Page {
    Link links[16];
    SidebarFocus focus;
    Byte menu[menuSize],data[menuDataSize],heading[itemSize],selected[itemSize];
    Byte values[3][itemSize],sidebar[36][itemSize];
    Byte* items[64];
    pad_controls::Row rows[3];
    pad_controls::Script close;
    struct Route {
        HandlerSet actions;
        const Handler* steps[16];
    } routes[4];
    U32 previous;
};
static_assert(sizeof(Page)<0x17000);
inline Page& page() {
    return *reinterpret_cast<Page*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x219000);
}
const char* nameOf(Locale v) {
    constexpr Key names[]={"English","Spanish","Russian","French","German","Italian",
        "English (UK)","Polish","Czech","Chinese (Simplified)","Chinese (Traditional)",
        "Japanese","Korean","Thai"};
    static_assert(sizeof(names)/sizeof(*names)==unknown);
    return tr(names[v]);
}
void redraw() {
    auto& p=page();
    auto& s=state();
    for (U32 j=0;j<3;j++) {
        auto& b=p.rows[j];
        const auto locale=s.choice[channels[j]];
        auto* end=appendText(b.label,nameOf(locale));
        if (locale!=british && s.pack[locale] && (s.pack[locale]->flags&optionalText))
            end=appendText(end," (MT)");
        if (s.temporary) appendText(appendText(end,"  * "),tr("Session only"));
        field<Rect>(b.item,0xa4)={};
        field<Rect>(p.values[j],0xa4)={};
    }
    field<Rect>(p.heading,0xa4)={};
    field<Rect>(p.selected,0xa4)={};
    for (auto& item:p.sidebar) field<Rect>(item,0xa4)={};
    for (auto& link:p.links) field<Rect>(link.button,0xa4)={};
}
void change(U32 j,bool forward=true) {
    auto& s=state();
    if (!(s.available&channels[j])) return;
    auto& locale=s.choice[channels[j]];
    for (U32 step=0;step<unknown;step++) {
        locale=Locale((locale+(forward ? 1u : unknown-1u))%unknown);
        if (s.enabled[locale]&channels[j]) break;
    }
    refresh();
    pad_controls::page().visible=0;
    Byte prefs[]={2,s.game,Byte(s.choice[interfaceText]|(s.choice[captions]<<4)),s.choice[voices]};
    if (!s.locked) ensureProfileDirs();
    s.temporary=s.locked || !split_profiles::writeAtomic(path,prefs,sizeof(prefs));
    redraw();
}
void navigate(const Byte* top) {
    auto& p=page();
    const U32 buttons=local_menu::personal().menuButtons&12u;
    const U32 press=buttons&~p.previous;
    p.previous=buttons;
    if (top==p.menu && (press==4 || press==8)) {
        for (U32 i=0;i<3;i++) if (field<U32>(p.rows[i].item,0x48)&2) { change(i,press==8); break; }
    }
}
Byte* find(Byte* ctx,const char* name) {
    for (U32 j=0;j<field<U32>(ctx,menuListCount);j++) {
        auto* m=field<Byte*>(ctx,menuList+4*j);
        if (m && textEquals(field<const char*>(m,4),name)) return m;
    }
    return nullptr;
}
Byte* button(Byte* m,const char* id) {
    if (!m || field<U32>(m,menuItemCount)>96) return nullptr;
    auto** items=field<Byte**>(m,menuItems);
    for (U32 i=0;items && i<field<U32>(m,menuItemCount);i++) if (items[i] &&
            field<U32>(items[i],itemType)==1 && textEquals(field<const char*>(items[i],0),id)) return items[i];
    return nullptr;
}
void clone(Byte* dest,Byte* source,Byte* parent,const char* id,const char* label,Rect r,const HandlerSet* action) {
    copyBytes(dest,source,itemSize);
    placeItem(dest,r);
    field<Byte*>(dest,itemParent)=parent;
    field<const char*>(dest,0)=id;
    field<const char*>(dest,0xe4)=label;
    field<U32>(dest,0x48)=action ? 0x10004 : 4;
    field<U32>(dest,itemTextExpression)=field<U32>(dest,0x148)=0;
    field<Rect>(dest,0xa4)={};
    field<const HandlerSet*>(dest,itemAction)=action;
}
bool create(Byte* ctx,Byte* controls,Byte* source) {
    auto& p=page();
    auto& total=field<U32>(ctx,menuListCount);
    auto** list=field<Byte**>(controls,menuItems);
    const bool playing=textEquals(field<const char*>(controls,4),"pc_options_controls_ingame");
    const U32 title=playing ? 29 : 36;
    if (!field<Byte*>(controls,0) || field<U32>(controls,menuItemCount)<=title || !list[title] ||
        !list[playing ? 9 : 13] ||
        !textEquals(field<const char*>(list[title],0xe4),"@MENU_CONTROLS") || total>636) return false;
    for (auto* id:ids) if (find(ctx,id)) return false;
    memset(&p,0,sizeof(p));
    const auto* close=p.close.make(closeSelf);
    auto add=[&](Byte* m,Byte* data,const char* id,bool empty) {
        copyBytes(m,controls,menuSize);
        copyBytes(data,field<const Byte*>(controls,0),menuDataSize);
        field<Byte*>(m,0)=data;
        field<const char*>(m,4)=id;
        if (empty) field<Rect>(m,8)={};
        field<U32>(m,menuItemCount)=0;
        field<Byte**>(m,menuItems)=nullptr;
        field<const HandlerSet*>(data,menuOnOpen)=empty ? close : nullptr;
        field<const HandlerSet*>(data,menuOnEscape)=empty ? nullptr : close;
        field<U32>(data,menuOnClose)=field<U32>(data,menuOnRequestClose)=0;
        field<U32>(data,menuKeyHandlers)=0;
        field<Byte*>(ctx,menuList+4*total++)=m;
    };
    add(p.menu,p.data,"mw3_languages",false);
    field<const HandlerSet*>(p.data,menuOnEscape)=field<const HandlerSet*>(
        field<const Byte*>(controls,0),menuOnEscape);
    U32 n=0;
    // Use the same vertical rhythm and left navigation as the native pages.
    // Keep focus and cached text rectangles private to this page.
    const U32 bar=playing ? 6 : 10;
    const float y=playing ? 153.334f : 173.334f;
    for (U32 i=0;i<title;i++) {
        if (!list[i] || i==bar+1 || (i>=title-7 && i<title-4)) continue;
        auto* item=p.sidebar[i];
        copyBytes(item,list[i],itemSize);
        field<Byte*>(item,itemParent)=p.menu;
        field<U32>(item,0x48)&=~3u;
        // The stock switch script knows only the built-in page names.
        // Close our page before dispatching its original tab action.
        if (i>=bar+2 && i<=bar+8 && !((i-bar)&1)) {
            const auto* original=field<const HandlerSet*>(item,itemAction);
            if (original && original->handlers && original->count<16) {
                auto& route=p.routes[(i-bar-2)/2];
                route.steps[0]=&p.close.body;
                for (U32 j=0;j<original->count;j++) route.steps[j+1]=original->handlers[j];
                route.actions={original->count+1,route.steps};
                field<const HandlerSet*>(item,itemAction)=&route.actions;
            }
        }
        if (i==bar) {
            auto highlight=field<Rect>(item,0x18);
            highlight.y=y+1.334f;
            placeItem(item,highlight);
            field<U32>(item,0x48)|=4;
        }
        p.items[n++]=item;
    }
    auto left=field<Rect>(list[bar+3],0x18);
    left.y=y;
    clone(p.selected,list[title],p.menu,"language_active",tr("LANGUAGES"),left,nullptr);
    field<U32>(p.selected,itemTextAlignment)=10;
    field<U32>(p.selected,0xc4)=field<U32>(source,0xc4);
    field<U32>(p.selected,0xd8)=field<U32>(source,0xd8);
    field<float>(p.selected,0xd4)=field<float>(source,0xd4);
    p.items[n++]=p.selected;
    clone(p.heading,list[title],p.menu,"language_title",tr("LANGUAGES"),field<Rect>(list[title],0x18),nullptr);
    p.items[n++]=p.heading;
    auto r=field<Rect>(source,0x18);
    for (U32 i=0;i<3;i++) {
        if (!(state().available&channels[i])) continue;
        auto& row=p.rows[i];
        add(row.menu,row.data,ids[i],true);
        clone(row.item,source,p.menu,ids[i],tr(labels[i]),r,row.script.make(actions[i]));
        p.items[n++]=row.item;
        auto value=r;
        value.x+=180;
        value.width-=180;
        clone(p.values[i],list[title],p.menu,"language_value",row.label,value,nullptr);
        field<U32>(p.values[i],0xc4)=field<U32>(source,0xc4);
        field<U32>(p.values[i],0xd8)=field<U32>(source,0xd8);
        field<float>(p.values[i],0xd4)=field<float>(source,0xd4);
        field<U32>(p.values[i],itemTextAlignment)=8;
        p.items[n++]=p.values[i];
        r.y+=20;
    }
    field<Byte**>(p.menu,menuItems)=p.items;
    field<U32>(p.menu,menuItemCount)=n;
    redraw();
    return true;
}
bool prepare(Byte* ctx,Byte* menu,const char* name) {
    auto& p=page();
    if (!state().available || !name) return false;
    if (menu==p.menu) { redraw(); return true; }
    for (U32 i=0;i<3;i++) if (menu==p.rows[i].menu) { change(i); return true; }
    if (!startsWith(name,"pc_options_") || field<U32>(ctx,menuListCount)>640 ||
        field<U32>(menu,menuItemCount)>=96 || !button(menu,"OPTIONS_LIST_0")) return false;
    bool playing=containsICase(name,"_ingame");
    auto* controls=find(ctx,playing ? "pc_options_controls_ingame" : "pc_options_controls");
    auto* source=button(controls,"movement");
    if (!source) return false;
    auto* existing=find(ctx,"mw3_languages");
    if (existing ? existing!=p.menu : !create(ctx,controls,source)) return false;
    auto** list=field<Byte**>(menu,menuItems);
    auto& n=field<U32>(menu,menuItemCount);
    for (auto& l:p.links) {
        if (l.parent==menu && list==l.items) return true;
        if (l.parent && l.parent!=menu) continue;
        auto* first=button(menu,"OPTIONS_LIST_0");
        auto r=field<Rect>(first,0x18);
        r.y=playing ? 153.334f : 173.334f;
        r.x=-64;
        r.width=276.67f;
        l.parent=menu;
        clone(l.button,source,menu,"mw3_language_link",tr("LANGUAGES"),r,
              l.open.make("\"play\" \"mouse_click\" ; \"close\" \"self\" ; \"open\" \"mw3_languages\" ; "));
        field<U32>(l.button,itemTextAlignment)=10;
        field<U32>(l.button,itemMaterial)=0;
        field<const HandlerSet*>(l.button,itemFocus)=p.focus.make(playing);
        field<const HandlerSet*>(l.button,0x110)=field<const HandlerSet*>(first,0x110);
        if (menu==controls && list==pad_controls::page().buttons) {
            pad_controls::page().link=l.button;
            pad_controls::page().visible=0;
            pad_controls::refresh(menu);
            return true;
        }
        memcpy(l.items,list,n*sizeof(Byte*));
        l.items[n++]=l.button;
        field<Byte**>(menu,menuItems)=l.items;
        return true;
    }
    return false;
}
}
