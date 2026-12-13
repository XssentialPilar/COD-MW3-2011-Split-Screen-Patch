#pragma once
// Black Tuesday. The script keeps its actor handle and J2 gets the native
// local player slot. Do not move the host or repurpose a named story actor.
namespace story {
struct State {
    U32 route,playing,visible;
    U8* soldier;
    U32 actor,model,kit,frames,reason;
    char names[2][32];
};
static_assert(__builtin_offsetof(State,names)==36 && sizeof(State)<=0x70);
inline State& state() { return *reinterpret_cast<State*>(CAMPAIGN_STATE); }
template<class T=U32> T& at(U8* p,U32 offset) { return *reinterpret_cast<T*>(p+offset); }
inline bool same(const char* a,const char* b) {
    if (!a) return false;
    while (*a && *a==*b) { ++a; ++b; }
    return *a==*b;
}
inline const char* name(U32 model) {
    if (!model || model>=2048) return nullptr;
    const auto* obj=reinterpret_cast<const char* const* const*>(0x13c0220)[model];
    return obj ? *obj : nullptr;
}
bool ally(U8* e,U32 team) {
    auto* sent=at<U8*>(e,ENT_OFF_SENTIENT);
    return e[0]==13 && at(e,0x110) && !at(e,ENT_OFF_CLIENT) && sent &&
        at<U8*>(sent,0)==e && at(sent,4)==team && at<int>(e,ENT_OFF_HEALTH)>0 &&
        !at(e,ENT_OFF_TAGINFO);
}
void label(char* dest,const char* text) {
    U32 j=0;
    for (;j<31 && text[j];++j) dest[j]=text[j];
    dest[j]=0;
}
void identify(State& s) {
    // Same friendly-name string as 5E5433, with the entity fallback at
    // 5E54F8. Own a copy so unloading/recycling the actor cannot dangle.
    auto id=at<unsigned short>(reinterpret_cast<U8*>(s.actor),0xd4);
    if (!id) id=at<unsigned short>(s.soldier,0x1c8);
    const auto* value=id ? reinterpret_cast<const char*(*)(U32)>(0x414290)(id) : nullptr;
    label(s.names[1],value && *value && !same(value,"none") ? value : "Ranger");
}
void body(U8* player,U8* actor) {
    at<unsigned short>(player,ENT_OFF_MODEL)=at<unsigned short>(actor,ENT_OFF_MODEL);
    // Only borrow model and tag indices from the current map. No handles,
    // pointers, attachment ownership or script references are shared.
    U32 i=0;
    for (;i<31;++i) {
        const auto m=at<unsigned short>(actor,0x1e0+2*i);
        if (!name(m)) break;
        at<unsigned short>(player,0x1e0+2*i)=m;
        at<unsigned short>(player,0x21e+2*i)=at<unsigned short>(actor,0x21e+2*i);
    }
    if (i<31) at<unsigned short>(player,0x1e0+2*i)=0;
}
void equip(U8* ps,U8* guest) {
    // A single initial grant from the mission's starting kit. Never copy
    // XP, events, movement, timers, hands in motion or the host's client id.
    if (at(guest,0x234)) return;
    for (U32 i=0x234;i<0x324;i+=4) at(guest,i)=at(ps,i);
    for (U32 i=0x354;i<0x480;i+=4) at(guest,i)=at(ps,i);
    at(guest,0x108)=at(ps,0x108);
    at(guest,0x324)=at(ps,0x324);
    at(guest,0x330)=at(ps,0x330);
}
void update(SpawnTelemetry* tel) {
    auto& s=state();
    ++s.frames;
    U8 *host=entityPtr(0),*guest=entityPtr(1);
    U8 *p=at<U8*>(host,ENT_OFF_CLIENT),*q=at<U8*>(guest,ENT_OFF_CLIENT);
    if (U32(p)!=0x1381d48 || U32(q)!=0x138ce0c || at(p,0x104) || at(q,0x104)!=1 ||
        !at(host,ENT_OFF_SENTIENT) || !at(guest,ENT_OFF_SENTIENT)) {
        s.visible=0; s.reason=1; return;
    }
    // A linked host is under scripted camera control in the opening sequence.
    if (at(host,ENT_OFF_TAGINFO) || at(p,4)!=0 || !at(p,0x108) || !at(p,0x330) ||
        at<int>(host,ENT_OFF_HEALTH)<=0 || at<int>(guest,ENT_OFF_HEALTH)<=0) {
        s.visible=0; s.reason=2; return;
    }
    const auto team=at(at<U8*>(host,ENT_OFF_SENTIENT),4);
    if (!team || team!=at(at<U8*>(guest,ENT_OFF_SENTIENT),4)) {
        s.visible=0; s.reason=3; return;
    }
    if (s.soldier && (!ally(s.soldier,team) || at(s.soldier,0x110)!=s.actor ||
        at<unsigned short>(s.soldier,ENT_OFF_MODEL)!=s.model)) {
        s.soldier=nullptr;
        s.visible=0;
    }
    if (!s.soldier) {
        U8 *pick=nullptr,*delta=nullptr;
        float best=1200.f*1200.f;
        for (U32 i=2;i<ENTITYNUM_WORLD;++i) {
            auto* e=entityPtr(i);
            if (!e[0xb0] || !ally(e,team)) continue;
            const auto* model=name(at<unsigned short>(e,ENT_OFF_MODEL));
            if (same(model,"body_delta_elite_assault_bb")) delta=e;
            if (!same(model,"body_rangers_bdu_assault_a")) continue;
            const auto* a=reinterpret_cast<float*>(e+ENT_OFF_ORIGIN);
            const auto* b=reinterpret_cast<float*>(host+ENT_OFF_ORIGIN);
            const float dz=a[2]-b[2];
            const float d=dist2DSq(a,b)+dz*dz;
            if (d<best && d>48.f*48.f && absF(dz)<150.f) { best=d; pick=e; }
        }
        if (!pick) { s.visible=0; s.reason=4; return; }
        s.actor=at(pick,0x110);
        s.model=at<unsigned short>(pick,ENT_OFF_MODEL);
        s.soldier=pick;
        if (delta && !at<unsigned short>(host,ENT_OFF_MODEL)) body(host,delta);
        body(guest,pick);
        label(s.names[0],"Frost");
        if (!s.kit) { equip(p,q); s.kit=1; }
        auto* pos=reinterpret_cast<float*>(pick+ENT_OFF_ORIGIN);
        float look[3]={0,at<float>(pick,0xfc),0};
        reinterpret_cast<LinkFn>(0x423c90)(pick);
        reinterpret_cast<EntityVecFn>(0x47ef00)(guest,pos);
        for (U32 i=0;i<3;++i) {
            at<float>(q,0x1c+4*i)=pos[i];
            at<float>(at<U8*>(guest,ENT_OFF_SENTIENT),0x14+4*i)=pos[i];
            at(q,0x28+4*i)=0;
        }
        reinterpret_cast<EntityVecFn>(0x52b6b0)(guest,look);
        reinterpret_cast<EntityVecFn>(0x5267a0)(guest,look);
        reinterpret_cast<LinkFn>(0x46e650)(guest);
    }
    // Keep script queries for the reserved soldier at the controlled pose.
    identify(s);
    for (U32 i=0;i<6;++i) at(s.soldier,0xec+4*i)=at(guest,0xec+4*i);
    syncPlayerWorldWeapon(0,tel);
    syncPlayerWorldWeapon(1,tel);
    s.reason=0;
    s.visible=1;
}
}
