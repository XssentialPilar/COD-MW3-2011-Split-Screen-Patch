#pragma once
namespace stock_prompt {
// Solo uses the stock panels, not the split-screen menu copies. Only add a
// decorative glyph. Leave native list entries, callbacks and unlock checks intact.
constexpr const char* screens[]={
    "popmenu_specops_survival","popmenu_specops_mission",
    "popup_modechoice","popup_modechoice_simple","popup_modechoice_dlc","popup_modechoice_simple_dlc",
    "popup_choose_content_survival","popup_choose_content_mission",
    "popup_choose_content_survival_simple","popup_choose_content_mission_simple"
};
constexpr U32 screenCount=sizeof(screens)/sizeof(screens[0]);
struct Overlays {
    Byte* mapItems[2][256];
    Byte* popupItems[screenCount-2][128];
    Byte icons[screenCount][itemSize];
};
static_assert(sizeof(Overlays)<=0x3000);
inline bool maps(const char* name) {return textEquals(name,screens[0]) || textEquals(name,screens[1]);}
void update(MenuStorage& storage,const Byte* top) {
    auto& layers=*reinterpret_cast<Overlays*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x213000);
    // A parent menu can still be painted underneath its modal child.
    for (auto& icon:layers.icons) field<U32>(icon,0x48)&=~4u;
    if (!top || !storage.front->mode.icon || !storage.prompts) return;
    const auto name=field<const char*>(top,4);
    U32 k=0;
    while (k<screenCount && !textEquals(name,screens[k])) ++k;
    if (k==screenCount) return;
    auto* items=k<2 ? layers.mapItems[k] : layers.popupItems[k-2];
    auto* icon=layers.icons[k];
    const U32 capacity=k<2 ? 256 : 128;
    auto* panel=const_cast<Byte*>(top);
    auto*& list=field<Byte**>(panel,menuItems);
    auto& count=field<U32>(panel,menuItemCount);
    if (!list || !count || count>capacity) return;
    auto& flags=field<U32>(icon,0x48);
    auto family=pad_icons::family(storage.prompts->host);
    if (!family) return;
    auto* material=pad_icons::material(pad_icons::tile(family,0));
    if (!material) return;
    if (list!=items) {
        if (count>=capacity) return;
        memcpy(items,list,4*count);
        copyBytes(icon,storage.front->mode.icon[0],itemSize);
        field<Byte*>(icon,itemParent)=panel;
        items[count++]=icon;
        list=items;
        flags&=~4u;
    }
    for (U32 i=0;i+1<count;i++) {
        const auto* button=list[i];
        if (!button || !(field<U32>(button,0x48)&2u) || !field<const HandlerSet*>(button,itemAction)) continue;
        Rect r=field<Rect>(button,4);
        if (k<2) {
            if (r.width<300 || r.horizontal!=1 || r.vertical!=1) continue;
            r={r.x+r.width-20,r.y+r.height*.5f-8,16,16,1,1};
        } else {
            const bool modes=k<6;
            if (modes ? (i!=5 && i!=7 && i!=9) : (i!=10 && i!=12)) continue;
            // The template's rectClient is a placeholder until the native
            // expressions run. The evaluated row already includes the panel
            // offset. Convert it only once for the new child item.
            const Rect parent=field<Rect>(panel,8);
            const float size=modes ? 19.f : 16.f;
            if (parent.width<size+8 || r.height<size || (modes && r.height<40)) continue;
            const float center=r.y+r.height*.5f-(modes ? 0.f : 3.f);
            if (center<parent.y+size*.5f || center>parent.y+parent.height-size*.5f) continue;
            r={parent.x+parent.width-8-size,center-size*.5f,size,size,2,2};
        }
        field<Rect>(icon,4)=r;
        const Rect parent=field<Rect>(panel,8);
        r.x-=parent.x;
        r.y-=parent.y;
        field<Rect>(icon,0x18)=r;
        field<Byte*>(icon,itemMaterial)=material;
        for (U32 channel=0;channel<4;channel++) field<float>(icon,0x50+4*channel)=1;
        flags|=4;
        break;
    }
}
}
