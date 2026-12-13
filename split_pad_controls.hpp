#pragma once
// Native Controls buttons. The engine recreates the list on each level load.
// No dependency on opening the Special Ops front-end or a sign-in first.
namespace pad_controls {
struct Script {
    Handler body;
    const Handler* pointer;
    HandlerSet actions;
    const HandlerSet* make(const char* command) {
        body={command,0}; pointer=&body; actions={1,&pointer};
        return &actions;
    }
};
struct Row {
    Byte item[itemSize],menu[menuSize],data[menuDataSize];
    Script script;
    char label[72];
};
struct Panel {
    Byte* parent;
    Byte* buttons[80];
    U32 base,visible,prefs;
    Script close;
    Row rows[8];
};
static_assert(sizeof(Panel)<0x3000);
inline Panel& page() {
    return *reinterpret_cast<Panel*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x210000);
}
constexpr const char* ids[]={"mw3_vibrate","mw3_bar","mw3_triggers","mw3_haptic","mw3_speaker","mw3_phones","mw3_gyro","mw3_gestures"};
#define PAD_ACTION(id) "\"play\" \"mouse_click\" ; \"open\" \"mw3_" id "\" ; "
constexpr const char* commands[]={PAD_ACTION("vibrate"),PAD_ACTION("bar"),PAD_ACTION("triggers"),PAD_ACTION("haptic"),
    PAD_ACTION("speaker"),PAD_ACTION("phones"),PAD_ACTION("gyro"),PAD_ACTION("gestures")};
#undef PAD_ACTION
constexpr const char* titles[]={"Vibraci\xf3n","Barra de luz","Gatillos adaptativos","Respuesta h\xe1ptica",
    "Altavoz del mando","Auriculares Bluetooth","Apuntar con giroscopio","Gestos del panel t\xe1\x63til"};
inline pad_api::Driver driver() {
    return *reinterpret_cast<pad_api::Driver*>(MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x207400);
}
U32 available() {
    using namespace pad_api;
    auto addr=MENU_DATA_ADDRESS+SPLIT_ARMORY_OFFSET+0x207400;
    auto* pads=reinterpret_cast<const Frame*>(addr+4);
    U32 mask=*reinterpret_cast<const U32*>(pads+4);
    U32 flags=Vibration;
    for (U32 i=0;i<4;i++) if (mask&(1u<<i)) {
        const auto& f=pads[i];
        if (!f.instance) continue;
        if (f.model>=DS4 && (f.features&2)) flags|=Lightbar;
        if (!(f.features&PhysicalSense) || (f.model!=Sense && f.model!=Edge)) continue;
        if (f.features&32) flags|=Triggers;
        if (f.features&(64|WirelessPCM)) flags|=Haptics;
        if (f.features&WirelessPCM) flags|=Speaker|Headset;
        if (f.features&8) flags|=AimGyro;
        if (f.features&4) flags|=Gestures;
    }
    return flags;
}
void refresh(const Byte* top) {
    auto& p=page();
    auto call=driver();
    if (!top || top!=p.parent || !call || field<Byte**>(top,menuItems)!=p.buttons) return;
    U32 visible=available(),prefs=call(pad_api::Settings,0,nullptr);
    if (p.visible==visible && p.prefs==prefs) return;
    U32 n=p.base;
    bool lost=false;
    for (U32 i=0;i<8;i++) {
        auto& row=p.rows[i];
        if (!(visible&(1u<<i))) {
            lost|=(field<U32>(row.item,0x48)&2)!=0;
            field<U32>(row.item,0x48)&=~2u;
            continue;
        }
        auto label=row.label;
        for (auto s=titles[i];*s;s++) *label++=*s;
        for (auto s=(prefs&(1u<<i)) ? "     S\xed" : "     No";*s;s++) *label++=*s;
        *label=0;
        // Invalidate cached glyph bounds after switching between Si and No.
        field<Rect>(row.item,0xa4)={};
        float y=153.334f+20*(n-p.base);
        field<float>(row.item,itemRectY)=field<float>(row.item,itemClientRectY)=y;
        p.buttons[n++]=row.item;
    }
    if (lost) field<U32>(p.rows[0].item,0x48)|=2;
    field<U32>(p.parent,menuItemCount)=n;
    p.visible=visible; p.prefs=prefs;
}
bool prepare(Byte* ctx,Byte* menu,const char* name) {
    auto& p=page();
    auto call=driver();
    if (!call) return false;
    for (U32 i=0;i<8;i++) if (menu==p.rows[i].menu) {
        if (available()&(1u<<i)) call(pad_api::Toggle,1u<<i,nullptr);
        refresh(p.parent);
        return true;
    }
    if (!textEquals(name,"pc_options_controls") && !textEquals(name,"pc_options_controls_ingame")) return false;
    auto count=field<U32>(menu,menuItemCount);
    auto list=field<Byte**>(menu,menuItems);
    if (menu==p.parent && list==p.buttons) {refresh(menu); return true;}
    U32 total=field<U32>(ctx,menuListCount);
    if (!list || !field<Byte*>(menu,0) || count>72 || total>632) return true;
    Byte* prototype=nullptr;
    for (U32 i=0;i<count;i++) if (list[i] && field<U32>(list[i],itemType)==1 &&
            textEquals(field<const char*>(list[i],0),"movement")) prototype=list[i];
    if (!prototype) return true;
    memset(&p,0,sizeof(p));
    p.parent=menu; p.base=count;
    memcpy(p.buttons,list,4*count);
    for (U32 i=0;i<8;i++) {
        auto& row=p.rows[i];
        copyBytes(row.item,prototype,itemSize);
        field<const char*>(row.item,0)=ids[i];
        field<const char*>(row.item,0xe4)=row.label;
        field<Byte*>(row.item,itemParent)=menu;
        field<U32>(row.item,0x48)=0x10004;
        field<U32>(row.item,itemVisibleExpression)=field<U32>(row.item,0x148)=0;
        field<U32>(row.item,itemTextExpression)=0;
        field<const HandlerSet*>(row.item,itemAction)=row.script.make(commands[i]);
        copyBytes(row.menu,menu,menuSize);
        copyBytes(row.data,field<const Byte*>(menu,0),menuDataSize);
        field<Byte*>(row.menu,0)=row.data;
        field<const char*>(row.menu,4)=ids[i];
        field<Rect>(row.menu,8)={};
        field<U32>(row.menu,menuItemCount)=0;
        field<Byte**>(row.menu,menuItems)=nullptr;
        field<const HandlerSet*>(row.data,menuOnOpen)=p.close.make(closeSelf);
        field<U32>(row.data,menuOnClose)=field<U32>(row.data,menuOnEscape)=0;
        field<U32>(row.data,menuOnRequestClose)=field<U32>(row.data,menuKeyHandlers)=0;
        U32 j=0;
        while (j<total && field<Byte*>(ctx,menuList+4*j)!=row.menu) j++;
        if (j==total) field<Byte*>(ctx,menuList+4*total++)=row.menu;
    }
    field<U32>(ctx,menuListCount)=total;
    field<Byte**>(menu,menuItems)=p.buttons;
    refresh(menu);
    return true;
}
}
