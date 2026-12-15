#pragma once
namespace campaign_menu {
// The host chooses a route before registration. Only the mission page arms
// a cooperative launch. The gameplay flag belongs to G_InitGame.
inline U32& route() { return *reinterpret_cast<U32*>(CAMPAIGN_STATE); }
constexpr U32 registration=1, mission=2;
constexpr char enter[]="\"play\" \"mouse_click\" ; \"close\" \"main_campaign\" ; "
    "\"close\" \"main_selection\" ; \"open\" \"mw3_so_join\" ; ";
constexpr char launch[]="\"play\" \"mouse_click\" ; \"setGameMode\" \"sp\" ; "
    "\"setdvar\" \"specialops\" 0 ; \"setdvar\" \"so_survival\" 0 ; "
    "\"setdvar\" \"ui_online_coop\" 0 ; \"setdvar\" \"splitscreen\" 0 ; "
    "\"setdvar\" \"ui_load_level\" \"ny_manhattan\" ; \"close\" \"self\" ; "
    "\"exec\" \"devmap sp_ny_manhattan\" ; ";
bool build(MenuStorage& s,const Byte* source) {
    const auto* start=appendScript(s,launch);
    const auto* back=appendScript(s,returnToJoin);
    s.campaignBack=appendScript(s,"\"close\" \"self\" ; \"open\" \"main_campaign\" ; ");
    s.campaignNext=appendScript(s,"\"close\" \"self\" ; \"open\" \"mw3_cp_mission\" ; ");
    s.campaignMission=cloneTextPanel(s,source,"mw3_cp_mission",tr("CAMPAIGN - SPLIT SCREEN"),
        tr("BLACK TUESDAY"),tr("BACK"),start,back,back);
    return start && back && s.campaignBack && s.campaignNext && s.campaignMission && s.guestContinue;
}
void bind(MenuStorage& s,bool campaign) {
    const auto* back=campaign ? s.campaignBack : s.soBack;
    s.chooseMode=campaign ? s.campaignNext : s.soNext;
    field<const HandlerSet*>(s.guestContinue,itemAction)=s.chooseMode;
    field<const HandlerSet*>(s.joinGuest.waitingItems[12],itemAction)=back;
    field<const HandlerSet*>(field<Byte*>(s.join,0),menuOnEscape)=back;
}
// Campaign uses pairs of items. Both focus markers follow the row variable.
// Derive the new row from New Game so it has no mission unlock predicate.
bool install(MenuStorage& s,Byte* menu) {
    constexpr char from[]="CAMPAIGN_BUTTON_LIST_1",to[]="CAMPAIGN_BUTTON_LIST_SPLIT";
    const auto** list=field<const Byte**>(menu,menuItems);
    if (list==s.campaignItems) return true;
    if (!list || field<U32>(menu,menuItemCount)!=34 || !list[16] ||
        !textEquals(field<const char*>(list[16],0),from)) return false;
    for (U32 i=0;i<36;++i) {
        const auto* source=list[i<18 ? i : i-2];
        if (!source) return false;
        if (i<18 || i>=30) { s.campaignItems[i]=source; continue; }
        auto* part=reserve<Byte>(s,itemSize);
        if (!part) return false;
        copyBytes(part,source,itemSize);
        const U32 old=(i-16)/2;
        if (!moveDown(s,part,old)) return false;
        if (!(i&1) && !updateFocus(s,part,old,i==18,from,to)) return false;
        if (i<20) field<U32>(part,0x48)&=~3u;
        if (i==18) {
            field<const char*>(part,0)=to;
            const auto* open=appendScript(s,enter);
            if (!open) return false;
            field<const HandlerSet*>(part,itemAction)=open;
        }
        if (i==19 && (!setLabel(s,part,tr("SPLIT SCREEN")) || !menu_pulse::splitTitle(s,part,from,to))) return false;
        s.campaignItems[i]=part;
    }
    shiftMenuCursor(menu,18,2);
    field<const Byte**>(menu,menuItems)=s.campaignItems;
    field<U32>(menu,menuItemCount)=36;
    return true;
}
}
