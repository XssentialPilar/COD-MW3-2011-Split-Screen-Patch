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
    const HandlerSet* make(bool playing,const char* row=nullptr) {
        U32 n=0;
        auto set=[&](U32 type,const char* key,U32 value) {
            auto& v=values[n];
            v.token={1,type==6 ? 2u : 0u,value};
            v.expression={1,&v.token};
            v.assignment={key,&v.expression};
            v.handler={&v.assignment,type};
            steps[n++]=&v.handler;
        };
        set(6,selection,reinterpret_cast<U32>(row ? row : "mw3_language_link"));
        set(4,currentRow,playing ? 6 : 7);
        set(6,"ui_buttonNavGroupName",reinterpret_cast<U32>("OPTIONS_LIST"));
        set(3,"ui_swfSelectionButtonVis",row ? 0 : 1);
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
    Byte* items[98];
    Byte button[itemSize],label[itemSize];
    pad_controls::Script open;
};
struct Page {
    Link links[16];
    SidebarFocus focus,rowFocus[3];
    Byte menu[menuSize],data[menuDataSize],heading[itemSize],selected[itemSize];
    Byte values[3][itemSize],sidebar[36][itemSize];
    Byte* items[64];
    pad_controls::Row rows[3];
    pad_controls::Script close;
    struct Route {
        HandlerSet actions;
        const Handler* steps[16];
    } routes[4];
    Byte active[itemSize];
    pad_controls::Script stay;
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
    for (auto& link:p.links) field<Rect>(link.label,0xa4)={};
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
// Keyboard, D-pad and stick repeats all reach this call after IW5 picks
// the active menu. Do not sample the pad again on the following frame.
extern "C" Byte* split_options_key(Byte* ctx,Byte* menu,U32 key,U32 down) {
    // Normal mouse clicks skip the text editor's hover refresh at 4DFDD8.
    // Resolve the active row before IW5 looks up its action. Enter and pad
    // confirmation must keep their own focus even with a visible cursor.
    if (down && key==0xc8 && menu && menu==campaign_rows::active(ctx) &&
        !*reinterpret_cast<const U32*>(0x1C0B1B0))
        split_campaign_pointer(ctx,1);
    auto& p=page();
    auto& pad=pad_controls::page();
    const bool horizontal=key==0x9c || key==0x9d;
    if (down && menu && menu==p.menu && field<Byte**>(menu,menuItems)==p.items &&
            (horizontal || key==13)) {
        for (U32 i=0;i<3;i++) {
            auto* item=p.rows[i].item;
            if ((field<U32>(item,0x48)&6)!=6 || !(state().available&channels[i])) continue;
            change(i,key!=0x9c);
            return item;
        }
    }
    if (down && horizontal && menu && menu==pad.parent && field<Byte**>(menu,menuItems)==pad.buttons) {
        for (U32 i=0;i<2;i++) {
            auto* item=pad.rows[i+8].item;
            if ((field<U32>(item,0x48)&6)!=6) continue;
            pad_controls::adjust(i,key==0x9d);
            pad_controls::refresh(menu);
            return item;
        }
    }
    return reinterpret_cast<Byte*(*)(Byte*,Byte*,U32,U32)>(0x4dfd30)(ctx,menu,key,down);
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
// Use the stock tab and its decorative caption separately. Their origins,
// widths and heights differ. The caption must never take input.
void tab(Byte* hit,Byte* label,Byte* parent,Byte* first,Byte* caption,bool playing,
         const HandlerSet* action) {
    const float delta=20.f*(playing ? 6 : 7);
    auto r=field<Rect>(first,0x18);
    r.y+=delta;
    clone(hit,first,parent,"mw3_language_link",nullptr,r,action);
    field<const HandlerSet*>(hit,itemFocus)=&page().focus.actions;
    r=field<Rect>(caption,0x18);
    r.y+=delta;
    clone(label,caption,parent,"language_active",tr("LANGUAGES"),r,nullptr);
    field<U32>(label,itemTextAlignment)=10;
    field<U32>(label,itemFocus)=field<U32>(label,0x110)=0;
}
bool create(Byte* ctx,Byte* controls,Byte* source) {
    auto& p=page();
    auto& total=field<U32>(ctx,menuListCount);
    auto** list=field<Byte**>(controls,menuItems);
    const bool playing=textEquals(field<const char*>(controls,4),"pc_options_controls_ingame");
    const U32 title=playing ? 29 : 36;
    const U32 bar=playing ? 6 : 10;
    if (!field<Byte*>(controls,0) || field<U32>(controls,menuItemCount)<=title || !list[title] ||
        !list[bar+2] || !list[bar+3] || field<U32>(list[bar+3],itemType)!=0 ||
        !textEquals(field<const char*>(list[title],0xe4),"@MENU_CONTROLS") || total>636) return false;
    for (auto* id:ids) if (find(ctx,id)) return false;
    memset(&p,0,sizeof(p));
    const auto* close=p.close.make(closeSelf);
    auto add=[&](Byte* m,Byte* data,const char* id,bool empty) {
        copyBytes(m,controls,menuSize);
        copyBytes(data,field<const Byte*>(controls,0),menuDataSize);
        field<Byte*>(m,0)=data;
        field<U32>(data,0x68)=~0u; // Never inherit the Controls cursor.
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
    field<const HandlerSet*>(p.data,menuOnOpen)=p.focus.make(playing);
    for (U32 i=0;i<title;i++) {
        if (!list[i] || (i>=title-7 && i<title-5)) continue;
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
        // Keep the stock highlight, shadow and prompt expressions live.
        p.items[n++]=item;
    }
    tab(p.active,p.selected,p.menu,list[bar+2],list[bar+3],playing,
        p.stay.make("\"play\" \"mouse_click\" ; "));
    p.items[n++]=p.active;
    p.items[n++]=p.selected;
    clone(p.heading,list[title],p.menu,"language_title",tr("LANGUAGES"),field<Rect>(list[title],0x18),nullptr);
    p.items[n++]=p.heading;
    auto r=field<Rect>(source,0x18);
    for (U32 i=0;i<3;i++) {
        if (!(state().available&channels[i])) continue;
        auto& row=p.rows[i];
        add(row.menu,row.data,ids[i],true);
        clone(row.item,source,p.menu,ids[i],tr(labels[i]),r,row.script.make(actions[i]));
        field<const HandlerSet*>(row.item,itemFocus)=p.rowFocus[i].make(playing,ids[i]);
        field<U32>(row.item,0x110)=0;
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
    if (menu==p.menu) {
        // Re-entry can come from a different tab or a dismissed popup.
        // Start on Languages. The next native Down visits the first option.
        for (U32 i=0;i<field<U32>(p.menu,menuItemCount);++i) {
            auto& flags=field<U32>(p.items[i],0x48);
            flags&=~3u;
            if (p.items[i]==p.active) {
                flags|=2u;
                field<U32>(p.data,0x68)=i;
            }
        }
        redraw();
        return true;
    }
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
    // Insert alongside the built-in tabs. Appending after the settings
    // made Up/Down visit the whole right column before Languages.
    auto* first=button(menu,"OPTIONS_LIST_0");
    U32 index=0;
    while (index<n && list[index]!=first) ++index;
    if (index+1>=n || !list[index+1] || field<U32>(list[index+1],itemType)!=0) return false;
    auto* caption=list[index+1];
    U32 at=index+2;
    for (U32 i=at;i<n;i++) if (list[i]) {
        // Sliders and list selectors can precede the first regular button.
        if (field<Rect>(list[i],0x18).x>=250.f && field<Rect>(list[i],0x18).height<=21.f &&
                field<const char*>(list[i],0)) { at=i; break; }
        if (field<U32>(list[i],itemType)!=1) continue;
        const char* id=field<const char*>(list[i],0);
        if (!id || !startsWith(id,"OPTIONS_LIST_")) { at=i; break; }
        at=i+1;
    }
    for (auto& l:p.links) {
        auto& pad=pad_controls::page();
        const bool integrated=menu==controls && list==pad.buttons;
        if (l.parent==menu && (list==l.items || (integrated && button(menu,"mw3_language_link")==l.button)))
            return true;
        if (l.parent && l.parent!=menu) continue;
        if (integrated && (at>pad.base || pad.base>72)) return false;
        l.parent=menu;
        tab(l.button,l.label,menu,first,caption,playing,
            l.open.make("\"play\" \"mouse_click\" ; \"close\" \"self\" ; \"open\" \"mw3_languages\" ; "));
        shiftMenuCursor(menu,at,2);
        auto** out=integrated ? list : l.items;
        if (!integrated) memcpy(out,list,at*sizeof(Byte*));
        for (U32 i=n;i>at;--i) out[i+1]=list[i-1];
        out[at]=l.button;
        out[at+1]=l.label;
        if (integrated) pad.base+=2;
        n+=2;
        field<Byte**>(menu,menuItems)=out;
        return true;
    }
    return false;
}
}
