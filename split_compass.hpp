#pragma once

inline bool compassPad() {
    if (*reinterpret_cast<const Byte*>(0xA98AAC) || local_pause::state().seat) return false;
    const auto seat=twoLocalClients() ? armory::view() : 1u;
    return (seat==1 || seat==2) && !(local_menu::owner()&seat) && split_pad_family();
}
// The PC preset can hold stance for 30 seconds. Crossfade it with the
// controller emblem, without changing the saved dvar or the keyboard HUD.
inline float fadeStance(float native) {
    // 55F0F0 can refresh the PC timestamp continuously while crouched.
    // Use the change in the committed pose, including the transition to standing.
    const auto pose=1+reinterpret_cast<U32(*)(U32,const U32*)>(INPUT_CONTEXT)(26,nullptr);
    auto& history=local_menu::personal().compass[twoLocalClients() && armory::view()==2];
    const auto now=*reinterpret_cast<const U32*>(0x984B78);
    if (!history.stance || now<history.last)
        history.changed=pose==1 ? now-2100u : now;
    else if (pose!=history.stance) history.changed=now;
    history.stance=pose;
    history.last=now;
    const auto elapsed=now-history.changed;
    if (!(native>0.f)) return native;
    if (elapsed>=2100) return 0.f;
    if (elapsed<=1750) return native;
    const float fade=(2100-elapsed)/350.f;
    return native<fade ? native : fade;
}
extern "C" float split_stance_alpha(U32 client) {
    const auto native=reinterpret_cast<float(*)(U32)>(0x4a2860)(client);
    return compassPad() ? fadeStance(native) : native;
}

// Use the arc's final, viewport-relative placement, after the engine's
// aspect and safe-area transforms. This call also draws unrelated pictures.
extern "C" void split_compass_pic(float x,float y,float w,float h,
    float s0,float t0,float s1,float t1,const float* color,Byte* m) {
    const auto pic=reinterpret_cast<void(*)(float,float,float,float,float,float,float,float,
        const float*,Byte*)>(0x4343a0);
    pic(x,y,w,h,s0,t0,s1,t1,color,m);
    if (!m || w<=0 || h<=0 || !textEquals(field<const char*>(m,0),"hud_weaponbar_circle") ||
        !compassPad()) return;
    // Player context is still bound here, so the fade is local to this HUD.
    if (!*reinterpret_cast<const U32*>(0xa86ac8) || !*reinterpret_cast<const U32*>(0xa7610c)) return;
    const float stance=fadeStance(reinterpret_cast<float(*)(U32)>(0x4a2860)(0));
    const float alpha=(color ? color[3] : 1.f)*(1.f-stance);
    if (!(alpha>0.f)) return;
    auto* icon=pad_icons::material(pad_icons::compassId);
    if (!icon) return;
    const float tint[]={1.f,1.f,1.f,alpha};
    const float size=w*(36.f/88.f);
    pic(x+(w-size)*.5f,y+h*(44.f/56.f)-size*.5f,size,size,0,0,1,1,tint,icon);
}
