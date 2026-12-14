#pragma once
// Black Tuesday. The script keeps its actor handle and J2 gets the native
// local player slot. Do not move the host or repurpose a named story actor.
namespace story {
struct Head {
    unsigned short model,tag;
    U32 mask;
};
struct State {
    U32 route,playing,visible;
    U8* soldier;
    U32 actor,model,kit,frames,reason;
    char names[2][32];
    Head head;
    float yaw;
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
    return e[0xb0] && e[0]==13 && at(e,0x110) && !at(e,ENT_OFF_CLIENT) && sent &&
        at<U8*>(sent,0)==e && at(sent,4)==team && at<int>(e,ENT_OFF_HEALTH)>0 &&
        !at(e,ENT_OFF_TAGINFO);
}
void label(char* dest,const char* text) {
    U32 j=0;
    for (;j<31 && text[j];++j) dest[j]=text[j];
    dest[j]=0;
}
void identify(State& s,U8* soldier) {
    // Same friendly-name string as 5E5433, with the entity fallback at
    // 5E54F8. Own a copy so unloading/recycling the actor cannot dangle.
    auto id=at<unsigned short>(at<U8*>(soldier,0x110),0xd4);
    if (!id) id=at<unsigned short>(soldier,0x1c8);
    const auto* value=id ? reinterpret_cast<const char*(*)(U32)>(0x414290)(id) : nullptr;
    label(s.names[1],value && *value && !same(value,"none") ? value : "Ranger");
}
Head head(U8* actor) {
    // In Manhattan the uniform includes the gear. Borrow the head and
    // its tag only. The player's DObj builder adds the loadout itself.
    for (U32 i=0;i<31;++i) {
        const auto m=at<unsigned short>(actor,0x1e0+2*i);
        if (!m) break;
        const auto* part=name(m);
        if (!part || part[0]!='h' || part[1]!='e' || part[2]!='a' ||
            part[3]!='d' || part[4]!='_') continue;
        return {m,at<unsigned short>(actor,0x21e+2*i),(at(actor,0x134)>>i)&1u};
    }
    return {};
}
void body(U8* player,U32 model,Head part) {
    at<unsigned short>(player,ENT_OFF_MODEL)=model;
    at(player,0x134)=part.mask;
    at<unsigned short>(player,0x1e0)=part.model;
    at<unsigned short>(player,0x21e)=part.tag;
    at<unsigned short>(player,0x1e2)=0;
}
void remember(State& s,SpawnTelemetry* tel,U8* e) {
    s.model=at<unsigned short>(e,ENT_OFF_MODEL);
    s.head=head(e);
    s.yaw=at<float>(e,0xfc);
    tel->lastX=at<float>(e,0xec);
    tel->lastY=at<float>(e,0xf0);
    tel->lastZ=at<float>(e,0xf4);
    identify(s,e);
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
void animate(U32 slot,U8* ps) {
    // The SO script enables the shared player branch. Manhattan normally
    // has no visible player model, so its parent can have zero weight even
    // while the engine is blending the running/standing clips underneath.
    auto* obj=reinterpret_cast<U8*(*)(U32)>(0x43c880)(slot);
    if (!obj) return;
    auto* tree=at<U8*>(obj,0);
    auto* bg=reinterpret_cast<U8*>(0x12cfc10);
    const U32 branch=at<unsigned short>(bg,0x863ae);
    const U32 count=at(bg,0xd000);
    if (!tree || !at(tree,0) || at(tree,0)!=at(bg,0x863a4) ||
        !branch || branch>=count || count>512 || at(ps,4)!=0) return;
    using Weight=float(*)(U8*,U32);
    using Blend=void(*)(U8*,U32,U32,float,float,float,U32,U32,U32);
    if (reinterpret_cast<Weight>(0x52cda0)(tree,branch)==0.0f)
        reinterpret_cast<Blend>(0x443700)(obj,branch,0,1.f,0.f,1.f,0,0,0);
    // Seed only an uninitialized slot. ClientEndFrame continues choosing
    // the movement and torso clips for each player independently.
    if (!at(ps,0x88)) {
        for (U32 i=1;i<count;++i) {
            if (same(reinterpret_cast<const char*>(bg+104*i),"pb_stand_alert")) {
                at(ps,0x88)=i|0x200;
                break;
            }
        }
    }
}
// Script positions can be inside a vehicle, on a step, or valid only for
// the smaller AI bounds. Test the actual player capsule at the soldier's
// feet, then search locally without moving J1 or continually recentering J2.
bool landing(const float* origin,float* pos) {
    for (int i=0;i<3;++i) if (!isFiniteFloat(origin[i])) return false;
    for (int r=0;r<=64;r+=32) {
        for (int y=-r;y<=r;y+=32) for (int x=-r;x<=r;x+=32) {
            if (x>-r && x<r && y>-r && y<r) continue;
            pos[0]=origin[0]+x;
            pos[1]=origin[1]+y;
            if (!farFromEarlierPlayers(1,pos,48.f*48.f) ||
                !standingFloor(pos[0],pos[1],origin[2],1,true,pos[2])) continue;
            if (r) {
                // Never search through an intervening wall.
                float start[3]={origin[0],origin[1],pos[2]};
                TraceResult tr;
                runCapsuleTrace(tr,start,pos,1);
                if (tr.startsolid || tr.allsolid || tr.fraction<1.f) continue;
            }
            return true;
        }
    }
    return false;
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
    const bool movie=at(host,ENT_OFF_TAGINFO) || at(p,4)!=0 ||
        at<int>(host,ENT_OFF_HEALTH)<=0;
    const auto team=at(at<U8*>(host,ENT_OFF_SENTIENT),4);
    if (!team || team!=at(at<U8*>(guest,ENT_OFF_SENTIENT),4)) {
        s.visible=0; s.reason=3; return;
    }
    if (movie && (s.kit || s.model || at(q,0x234) || at<int>(host,ENT_OFF_HEALTH)<=0)) {
        s.visible=0; s.reason=2; return;
    }
    if (s.soldier && (!ally(s.soldier,team) || at(s.soldier,0x110)!=s.actor ||
        at<unsigned short>(s.soldier,ENT_OFF_MODEL)!=s.model)) {
        // The mission may retire its AI after a trigger. J2 already owns
        // the playable body. Release only the reference to the old AI.
        s.soldier=nullptr;
        s.actor=0;
    }
    if (!s.kit && at(q,0x234) && same(name(at<unsigned short>(guest,ENT_OFF_MODEL)),
                                     "body_rangers_bdu_assault_a")) {
        // A checkpoint restores both players. Never warp to a new actor
        // or overwrite the restored inventory with the host's current one.
        s.model=at<unsigned short>(guest,ENT_OFF_MODEL);
        s.kit=1;
        label(s.names[0],"Frost");
        if (!s.names[1][0]) label(s.names[1],"Ranger");
        tel->weapons[0]={};
        tel->weapons[1]={};
    }
    if (!s.kit) {
        U8 *pick=nullptr,*delta=nullptr;
        float best=1200.f*1200.f;
        for (U32 i=2;i<ENTITYNUM_WORLD;++i) {
            auto* e=entityPtr(i);
            if (!ally(e,team)) continue;
            const auto* model=name(at<unsigned short>(e,ENT_OFF_MODEL));
            if (same(model,"body_delta_elite_assault_bb")) delta=e;
            if (!same(model,"body_rangers_bdu_assault_a")) continue;
            const auto* a=reinterpret_cast<float*>(e+ENT_OFF_ORIGIN);
            const auto* b=reinterpret_cast<float*>(host+ENT_OFF_ORIGIN);
            const float dz=a[2]-b[2];
            const float d=dist2DSq(a,b)+dz*dz;
            if (d<best && d>48.f*48.f && absF(dz)<150.f) { best=d; pick=e; }
        }
        if (movie || !at(p,0x108) || !at(p,0x330) || at<int>(guest,ENT_OFF_HEALTH)<=0) {
            // The intro can retire all Rangers before it gives control
            // back. Save values only. No AI is frozen during the cutscene.
            if (!s.model && pick) remember(s,tel,pick);
            s.visible=0; s.reason=2; return;
        }
        if (!pick && !same(name(s.model),"body_rangers_bdu_assault_a")) {
            s.visible=0; s.reason=4; return;
        }
        const bool linked=pick && pick[ENT_OFF_LINKED];
        if (pick) {
            remember(s,tel,pick);
            reinterpret_cast<LinkFn>(0x423c90)(pick);
        }
        const float origin[3]={tel->lastX,tel->lastY,tel->lastZ};
        float pos[3],fallbackAngles[3];
        if (!landing(origin,pos) && !pickDistinctSpawn(1,origin,pos,fallbackAngles)) {
            if (linked) reinterpret_cast<LinkFn>(0x46e650)(pick);
            s.visible=0; s.reason=5; return;
        }
        s.actor=pick ? at(pick,0x110) : 0;
        s.soldier=pick;
        if (delta && !at<unsigned short>(host,ENT_OFF_MODEL)) {
            body(host,at<unsigned short>(delta,ENT_OFF_MODEL),head(delta));
            tel->weapons[0]={};
        }
        body(guest,s.model,s.head);
        tel->weapons[1]={};
        label(s.names[0],"Frost");
        equip(p,q);
        s.kit=1;
        float look[3]={0,s.yaw,0};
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
    if (s.soldier)
        for (U32 i=0;i<6;++i) at(s.soldier,0xec+4*i)=at(guest,0xec+4*i);
    syncPlayerWorldWeapon(0,tel);
    syncPlayerWorldWeapon(1,tel);
    animate(0,p);
    animate(1,q);
    s.reason=0;
    s.visible=1;
}
}
