#pragma once

namespace menu_pulse {
// moveDown already made a private array of float expressions. Its RGB
// statements still point at Solo Play, including both selection predicates.
bool splitTitle(MenuStorage& s,Byte* label,const char* from=soloButtonName,const char* to=newButtonName) {
    auto* colors=field<FloatExpression*>(label,itemFloats);
    U32 changed=0;
    for (U32 i=0;i<field<U32>(label,itemFloatCount);++i) {
        auto& expr=colors[i];
        if (expr.field<4 || expr.field>6) continue;
        auto* statement=copyStatement(s,expr.statement,96);
        if (!statement) return false;
        U32 matches=0;
        for (U32 j=0;j<statement->count;++j) {
            auto& t=const_cast<Token*>(statement->tokens)[j];
            if (t.kind==1 && t.type==2 && textEquals(reinterpret_cast<const char*>(t.data),from)) {
                t.data=reinterpret_cast<U32>(to);
                ++matches;
            }
        }
        if (matches!=2) return false;
        expr.statement=statement;
        changed|=1u<<(expr.field-4);
    }
    return changed==7;
}

// The native chooser evaluates select(clockSource(), pulseA, pulseB)
// inside a selection predicate. Keep the two original functions, including
// their clock, amplitude and phase. The local button supplies the predicate.
bool prepare(MenuStorage& s,const Byte* source) {
    const auto* title=field<const Byte* const*>(source,menuItems)[6];
    const auto* attrs=field<const FloatExpression*>(title,itemFloats);
    if (!attrs || field<U32>(title,itemFloatCount)!=7) return false;
    const auto* rgb=attrs[2].statement;
    if (attrs[2].field!=4 || !rgb || !rgb->tokens || rgb->count!=75) return false;
    const Token* branch=rgb->tokens+63;
    constexpr U32 ops[]={227,228,1,17,3,17,3,1};
    for (U32 i=0;i<8;++i) {
        const bool fn=i==4 || i==6;
        if (branch[i].kind!=U32(fn) || branch[i].type!=ops[i] || (fn && !branch[i].data)) return false;
    }
    auto* pulse=reserve<Statement>(s,statementSize);
    if (!pulse) return false;
    copyBytes(reinterpret_cast<Byte*>(pulse),reinterpret_cast<const Byte*>(rgb),statementSize);
    pulse->tokens=branch;
    pulse->count=8;
    for (U32 i=0;i<3;++i) s.front->pulse[i]={4+i,pulse};
    // Profile overlays retain their own native layout expressions. Their
    // copied difficulty-menu group is not the active navigation group.
    Byte* overlays[]={s.profile,s.profileOptions,s.guestSelect,s.devicePanel,s.guestDevicePanel,s.campaignMission};
    for (auto* menu : overlays) {
        auto** items=field<Byte**>(menu,menuItems);
        for (U32 i=11;i<field<U32>(menu,menuItemCount);i+=2) {
            auto* text=items[i];
            const auto* src=field<const FloatExpression*>(text,itemFloats);
            const U32 n=field<U32>(text,itemFloatCount);
            if (n>12 || (n && !src)) return false;
            auto* layout=reserve<FloatExpression>(s,(n+3)*sizeof(FloatExpression));
            if (!layout) return false;
            U32 used=0;
            for (U32 j=0;j<n;++j) if (src[j].field<4 || src[j].field>6) layout[used++]=src[j];
            for (U32 j=0;j<3;++j) layout[used+j]=s.front->pulse[j];
            field<FloatExpression*>(text,itemFloats)=layout;
            field<U32>(text,itemFloatCount)=used;
        }
    }
    return true;
}

inline bool selected(const Byte* b) {
    return b && (field<U32>(b,0x48)&2u);
}

Byte* active(MenuStorage& s,const Byte* panel) {
    if (!panel) return nullptr;
    auto& ui=*s.front;
    if (panel==s.join) {
        auto** list=field<Byte**>(panel,menuItems);
        const U32 count=field<U32>(panel,menuItemCount);
        // Join has three sets of controls and the card elements are interleaved.
        // Pair each action with the text at its own baseline, never a name,
        // rank, glyph, guest hint or the passive waiting line.
        Byte* fallback=nullptr;
        for (U32 i=10;i<count;++i) {
            auto* b=list[i];
            if (field<U32>(b,itemType)!=1 || !field<const HandlerSet*>(b,itemAction)) continue;
            const float y=field<Rect>(b,0x18).y;
            if (!selected(b) && (s.joinedPad ? i!=10 : y!=83)) continue;
            for (U32 j=11;j<count;++j) {
                const auto& r=field<Rect>(list[j],0x18);
                if (r.y==y && r.width==240 && r.height==20 && field<U32>(list[j],itemTextExpression)) {
                    if (selected(b)) return list[j];
                    fallback=list[j];
                    break;
                }
            }
        }
        return fallback;
    }
    if (panel==s.campaignMission || panel==s.profile || panel==s.profileOptions || panel==s.guestSelect ||
        panel==s.devicePanel || panel==s.guestDevicePanel) {
        auto** list=field<Byte**>(panel,menuItems);
        for (U32 i=10;i+1<field<U32>(panel,menuItemCount);i+=2)
            if (selected(list[i])) return list[i+1];
        return nullptr;
    }
    const bool maps=panel==s.survival || panel==s.missions;
    auto* f=maps ? &ui.maps[panel==s.missions] :
        panel==s.modes ? &ui.mode :
        panel==ui.packs[0] || panel==ui.packs[1] ? &ui.pack[panel==ui.packs[1]] :
        panel==s.survivalSetup || panel==s.missionSetup ? &ui.room[panel==s.missionSetup] : nullptr;
    if (!f) return nullptr;
    if (selected(f->summary)) return f->summaryLabel;
    if (selected(f->back)) return f->backLabel;
    if (maps) return nullptr; // the map list already has the native RGB expressions
    for (U32 i=0;i<f->rows;++i) if (selected(f->buttons[i])) return f->labels[i];
    return f->labels[0];
}

void update(MenuStorage& s,const Byte* panel) {
    auto& ui=*s.front;
    auto* label=active(s,panel);
    auto* prev=ui.highlighted;
    if (prev==label) return;
    if (prev) {
        field<U32>(prev,itemFloatCount)=ui.restingCount;
        field<const FloatExpression*>(prev,itemFloats)=ui.resting;
        for (U32 i=0;i<3;++i) field<float>(prev,0x50+4*i)=ui.restingColor[i];
    }
    ui.highlighted=label;
    if (!label) return;
    ui.restingCount=field<U32>(label,itemFloatCount);
    ui.resting=field<const FloatExpression*>(label,itemFloats);
    for (U32 i=0;i<3;++i) ui.restingColor[i]=field<float>(label,0x50+4*i);
    if (!ui.restingCount) field<const FloatExpression*>(label,itemFloats)=ui.pulse;
    field<U32>(label,itemFloatCount)=ui.restingCount+3;
}
}
