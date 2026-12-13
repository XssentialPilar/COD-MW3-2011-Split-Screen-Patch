#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define SDL_MAIN_HANDLED
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "pad_api.h"
#include "pcm.hpp"
#include "adapter.hpp"
#include "bluetooth.hpp"
#include <atomic>
using namespace pad_api;

namespace {
enum Feature : unsigned {
    Rumble=1, Led=2, Touch=4, Gyro=8, Accel=16, Adaptive=32, Audio=64, Pressure=128, Paddles=256
};
struct Pending { Output out; DWORD at; };
struct Box { Frame frames[4]; Pending effects[4]; DWORD at; };
static Box box;
static SRWLOCK lock=SRWLOCK_INIT;
static HANDLE finish,worker;
static wchar_t ini[1024],logfile[1024];
static bool com;
static std::atomic<unsigned> options{Defaults};
static unsigned saved=Defaults;
static bool fastTimer;
static unsigned change(unsigned value,unsigned flag) {
    value^=flag;
    if ((value&flag) && flag==Speaker) value&=~pad_api::Headset;
    if ((value&flag) && flag==pad_api::Headset) value&=~Speaker;
    return value;
}
static const wchar_t* names[]={L"Unknown",L"DS2",L"Sixaxis",L"DS3",L"DS4",L"DS4v2",L"DS4Adapter",L"DualSense",L"Edge"};
static const wchar_t* motionKeys[]={L"RearRight",L"RearLeft",L"FnRight",L"FnLeft",L"TouchClick",L"MicButton"};
static const unsigned fallbackKeys[]={0x1000,0x2000,0x80,0x40,0x20,0};
static void note(const wchar_t* fmt,...) {
    FILE* f=_wfopen(logfile,L"a");
    if (!f) return;
    va_list args;
    va_start(args,fmt);
    vfwprintf(f,fmt,args);
    va_end(args);
    fputwc(L'\n',f);
    fclose(f);
}
static unsigned fingerprint(unsigned hash,const char* text) {
    if (text) for (;*text;text++) hash=(hash^(unsigned char)*text)*16777619u;
    return hash;
}
static Model classify(unsigned v,unsigned p,const char* name) {
    if (v==0x054c) switch (p) {
        case 0x0268: return name && SDL_strcasestr(name,"sixaxis") ? Sixaxis : DS3;
        case 0x05c4: return DS4;
        case 0x09cc: return DS4v2;
        case 0x0ba0: return DS4Adapter;
        case 0x0ce6: return Sense;
        case 0x0df2: return Edge;
    }
    switch ((v<<16)|p) {
        case 0x08100003: case 0x09258888: case 0x66660667: case 0x146b0303:
        case 0x0d9d3013: case 0x66668804: case 0x04d90002: case 0x11ff3341:
        case 0x08100001: case 0x25630575: return DS2;
    }
    return name && (SDL_strcasestr(name,"PS2 controller") || SDL_strcasestr(name,"PS2 adapter"))
        ? DS2 : pad_api::Unknown;
}
struct Profile {
    wchar_t product[20],device[32];
    void init(unsigned v,unsigned p,unsigned key) {
        swprintf(product,20,L"%04X:%04X",v,p);
        swprintf(device,32,L"%ls-%08X",product,key);
    }
    unsigned get(const wchar_t* field,unsigned fallback) const {
        auto base=GetPrivateProfileIntW(L"Default",field,fallback,ini);
        auto shared=GetPrivateProfileIntW(product,field,base,ini);
        return GetPrivateProfileIntW(device,field,shared,ini);
    }
    Model select(Model model) const {
        wchar_t shared[32],value[32];
        GetPrivateProfileStringW(product,L"Model",L"Auto",shared,32,ini);
        GetPrivateProfileStringW(device,L"Model",shared,value,32,ini);
        if (!_wcsicmp(value,L"Off")) return pad_api::Unknown;
        for (unsigned i=DS2;i<=Edge;i++) if (!_wcsicmp(value,names[i])) return (Model)i;
        return model;
    }
};
struct Pad {
    SDL_Gamepad* handle;
    Frame f;
    Pcm pcm;
    sony::Wireless wireless;
    unsigned rgb;
    DWORD retry,lightTime,rumbleRetry,triggerRetry;
    bool wantsBt;
    unsigned identity,keys[6],gain,force,motion,tilt;
    unsigned trigger,seat,rumble,fingers;
    DWORD rumbleTime,swipeTime,lastPower,opened,checkPcm;
    float x,y;
    unsigned swipe;
    bool gestures,tracking,wantsPcm;
};
static Pad ports[4];
static unsigned reservations[4];
static unsigned limit(unsigned x,unsigned max) { return x<max ? x : max; }
static short saturate(int n) { return short(n>32767 ? 32767 : n< -32768 ? -32768 : n); }
static unsigned char analog(int n) { return n>0 ? (unsigned char)((n*255+16383)/32767) : 0; }
static short motionAxis(short stick,float speed,unsigned percent) {
    if (!isfinite(speed) || fabsf(speed)<.042f || !percent) return stick;
    float delta=fminf(fabsf(speed)*percent*115.f,24967.f);
    if (abs((int)stick)<7800) stick=0;
    int extent=(int)delta+(stick==0 ? 7800 : 0);
    return saturate(stick+(speed>0 ? extent : -extent));
}
static void sample(Pad& d,DWORD now) {
    auto& f=d.f;
    auto& pad=f.pad;
    auto* h=d.handle;
    ++pad.packet;
    pad.buttons=0;
    const unsigned map[]={0x1000,0x2000,0x4000,0x8000,0x20,0,0x10,0x40,0x80,0x100,0x200,1,2,4,8};
    static_assert(SDL_GAMEPAD_BUTTON_DPAD_RIGHT==14);
    for (unsigned i=0;i<15;i++)
        if (map[i] && SDL_GetGamepadButton(h,(SDL_GamepadButton)i)) pad.buttons|=map[i];
    const SDL_GamepadButton extras[]={SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1,SDL_GAMEPAD_BUTTON_LEFT_PADDLE1,
        SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2,SDL_GAMEPAD_BUTTON_LEFT_PADDLE2,SDL_GAMEPAD_BUTTON_TOUCHPAD,
        SDL_GAMEPAD_BUTTON_MISC1};
    f.extras=0;
    for (int i=0;i<6;i++) if (SDL_GetGamepadButton(h,extras[i])) {
        f.extras|=1u<<i;
        pad.buttons|=d.keys[i];
    }
    pad.leftX=SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_LEFTX);
    pad.leftY=saturate(-SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_LEFTY));
    pad.rightX=SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_RIGHTX);
    pad.rightY=saturate(-SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_RIGHTY));
    pad.leftTrigger=analog(SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
    pad.rightTrigger=analog(SDL_GetGamepadAxis(h,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
    if (f.features&Pressure) {
        auto joy=SDL_GetGamepadJoystick(h);
        for (int i=0;i<10;i++) f.pressure[i]=(SDL_GetJoystickAxis(joy,i+6)+32768)/257;
    }
    bool gyro=(f.features&Gyro) && SDL_GetGamepadSensorData(h,SDL_SENSOR_GYRO,f.gyro,3);
    bool accel=(f.features&Accel) && SDL_GetGamepadSensorData(h,SDL_SENSOR_ACCEL,f.acceleration,3);
    const auto prefs=options.load();
    const auto sensitivity=(f.features&PhysicalSense) ?
        ((prefs&AimGyro) ? (d.motion ? d.motion : 55u) : 0u) : d.motion;
    if (pad.leftTrigger>48) {
        if (gyro && sensitivity) {
            float yaw=-f.gyro[1];
            if (accel) {
                float y=f.acceleration[1],z=f.acceleration[2],g=hypotf(y,z);
                if (g>7 && g<13) yaw=-(y*f.gyro[1]+z*f.gyro[2])/g;
            }
            pad.rightX=motionAxis(pad.rightX,yaw,sensitivity);
            pad.rightY=motionAxis(pad.rightY,f.gyro[0],sensitivity);
        } else if (accel && d.tilt) {
            pad.rightX=motionAxis(pad.rightX,f.acceleration[0]*.23f,d.tilt);
            pad.rightY=motionAxis(pad.rightY,-f.acceleration[2]*.23f,d.tilt);
        }
    }
    for (unsigned i=0;i<d.fingers;i++) {
        Finger& finger=f.fingers[i];
        bool down=false;
        if (SDL_GetGamepadTouchpadFinger(h,0,i,&down,&finger.x,&finger.y,&finger.pressure) && down)
            finger.down=1;
        else finger={};
    }
    if ((f.features&PhysicalSense) ? (prefs&Gestures)!=0 : d.gestures) {
        auto& t=f.fingers[0];
        if (!t.down) d.tracking=false;
        else if (!d.tracking) { d.tracking=true; d.x=t.x; d.y=t.y; }
        else if (d.x>=0 && !(f.extras&16) && !f.fingers[1].down) {
            float dx=t.x-d.x,dy=t.y-d.y;
            if (fabsf(dx)>.33f || fabsf(dy)>.4f) {
                d.swipe=fabsf(dx)>fabsf(dy) ? (dx>0 ? 8 : 4) : (dy>0 ? 2 : 1);
                d.swipeTime=now; d.x=-1;
            }
        }
        if (now-d.swipeTime<70) pad.buttons|=d.swipe;
    }
    if (now-d.lastPower>=2000 || !d.lastPower) {
        f.battery=-1;
        SDL_GetGamepadPowerInfo(h,&f.battery);
        d.lastPower=now;
    }
}

struct Effects { unsigned char bytes[47]; };
static Effects triggers(unsigned combined) {
    Effects e{};
    e.bytes[0]=0x0c;
    for (int i=0;i<2;i++) {
        auto trigger=e.bytes+10+11*i;
        unsigned value=(combined>>(i*8))&255;
        trigger[0]=value ? 1 : 5;
        if (value) { trigger[1]=i ? 24 : 38; trigger[2]=value; }
    }
    return e;
}
static Output current(const Pending& p,unsigned id,DWORD now) {
    return p.out.instance==id && p.out.seat && p.out.seat<=2 && now-p.at<150 ? p.out : Output{};
}
static unsigned light(const Output& out,DWORD now) {
    if (!out.seat) return 0;
    unsigned health=(out.pulse>>16)&255, hit=out.pulse>>24;
    unsigned base=out.seat==1 ? 0x1654b5 : 0xc57212;
    if (health && health<=30) {
        unsigned t=(now/8)%128;
        base=(70+(t<=64 ? t : 128-t)*2)<<16 | 0x0604;
    }
    auto blend=[&](unsigned channel,unsigned to) {return (((base>>channel)&255)*(255-hit)+to*hit)/255;};
    return (blend(16,240)<<16)|(blend(8,10)<<8)|blend(0,6);
}
static void output(Pad& d,Output out,DWORD now) {
    auto& f=d.f;
    if (d.seat!=out.seat) {
        d.seat=out.seat;
        if (d.seat && (f.features&Led)) SDL_SetGamepadPlayerIndex(d.handle,d.seat-1);
        d.lightTime=now-40;
        d.rgb=~0u; // SDL can reset the bar when the player index changes.
    }
    const unsigned prefs=options.load();
    const unsigned rgb=(prefs&Lightbar) ? light(out,now) : 0;
    if ((f.features&Led) && rgb!=d.rgb && now-d.lightTime>=32) {
        if (SDL_SetGamepadLED(d.handle,rgb>>16,(rgb>>8)&255,rgb&255)) d.rgb=rgb;
        d.lightTime=now;
    }
    if (!(prefs&Vibration)) out.motors=0;
    const unsigned target=out.seat && game_audio::mix.stream ? prefs&(Speaker|pad_api::Headset) : 0;
    unsigned low=limit((out.motors&65535)*d.gain/100,65535);
    unsigned high=limit((out.motors>>16)*d.gain/100,65535);
    unsigned packed=low|(high<<16);
    const bool hd=(prefs&Haptics)!=0;
    if (f.features&WirelessPCM) {
        if (d.wireless.update(hd ? packed : 0,target,SDL_GetTicksNS())) {
            if (hd) low=high=packed=0;
            if (target || d.wireless.tail) fastTimer=true;
        } else {
            d.wireless.close();
            f.features&=~WirelessPCM;
            d.retry=now;
            note(L"port %u: Bluetooth output failed, using rumble",f.instance);
        }
    }
    if (f.features&Audio) {
        if (d.pcm.update(hd ? packed : 0)) { if (hd) low=high=packed=0; }
        else {
            d.pcm.close();
            f.features&=~Audio;
            d.checkPcm=now;
            note(L"port %u: audio disconnected, fallback rumble",f.instance);
        }
    }
    unsigned force=0;
    if (out.seat && (prefs&Triggers) && (f.features&Adaptive)) {
        unsigned right=(28+(out.pulse&65535)/900)*d.force/100;
        unsigned left=(f.pad.leftTrigger>32 ? 40 : 18)*d.force/100;
        force=right|(left<<8);
    }
    const bool changed=force!=d.trigger;
    if (changed && (!d.triggerRetry || now-d.triggerRetry>=250)) {
        Effects packet=triggers(force);
        if (SDL_SendGamepadEffect(d.handle,&packet,sizeof(packet))) {d.trigger=force; d.triggerRetry=0;}
        else {
            d.triggerRetry=now;
            if (d.trigger) {
                packet=triggers(0);
                if (SDL_SendGamepadEffect(d.handle,&packet,sizeof(packet))) d.trigger=0;
            }
            if (d.trigger) note(L"port %u: trigger release pending",f.instance);
        }
    }
    if ((f.features&Rumble) && (!d.rumbleRetry || now-d.rumbleRetry>=100) && (packed!=d.rumble || (packed && (changed || now-d.rumbleTime>=48)))) {
        if (!SDL_RumbleGamepad(d.handle,low,high,packed ? 95 : 0)) {
            if (!d.rumbleRetry) note(L"port %u: rumble interrupted; retrying",f.instance);
            d.rumbleRetry=now;
            return;
        }
        d.rumbleRetry=0;
        d.rumbleTime=now;
        d.rumble=packed;
    }
}
static void detach(Pad& d) {
    if (!d.handle) return;
    output(d,{},GetTickCount());
    d.pcm.close();
    d.wireless.close();
    SDL_CloseGamepad(d.handle);
    note(L"port %u: disconnected",d.f.instance);
    d={};
}
static void tryPcm(Pad& d,DWORD now) {
    if (d.wantsBt && !(d.f.features&WirelessPCM) && (!d.retry || now-d.retry>=5000)) {
        if (d.wireless.open(SDL_GetGamepadPath(d.handle))) {
            d.f.features|=WirelessPCM;
            note(L"port %u: experimental Bluetooth HID open",d.f.instance);
        }
        d.retry=now;
    }
    if (!d.wantsPcm || (d.f.features&Audio) || d.rumble) return;
    d.checkPcm=now;
    if (d.pcm.open(SDL_GetGamepadPath(d.handle))) {
        d.f.features|=Audio;
        note(L"port %u: USB quad PCM active",d.f.instance);
    }
}
static void attach(SDL_JoystickID id,DWORD now) {
    for (auto& d:ports) if (d.handle && d.f.instance==id) return;
    unsigned v=SDL_GetGamepadVendorForID(id),p=SDL_GetGamepadProductForID(id);
    const char* path=SDL_GetGamepadPathForID(id);
    if (path && SDL_strcasestr(path,"IG_")) return; // already in the game's XInput bank
    Model original=classify(v,p,SDL_GetJoystickNameForID(id));
    if ((original==DS3 || original==Sixaxis) && adapter::isClassic(path)) original=DS2;
    Profile profile{};
    profile.init(v,p,fingerprint(2166136261u,path));
    Model model=profile.select(original);
    if (!model) return;
    auto* h=SDL_OpenGamepad(id);
    if (!h) { note(L"open failed %ls",profile.device); return; }
    const char* serial=SDL_GetGamepadSerial(h);
    unsigned identity=fingerprint((v<<16)|p,serial && *serial ? serial : path);
    int index=-1;
    for (int i=0;i<4;i++) if (!ports[i].handle) {
        if (reservations[i]==identity) { index=i; break; }
        if (index<0 || (reservations[index] && !reservations[i])) index=i;
    }
    if (index<0) { SDL_CloseGamepad(h); return; }
    reservations[index]=identity;
    Pad& d=ports[index];
    d.handle=h; d.identity=identity; d.opened=now;
    if (!(options.load()&Lightbar)) d.rgb=~0u;
    auto& f=d.f;
    f.instance=id; f.vendor=v; f.product=p; f.model=model; f.battery=-1;
    f.connection=SDL_GetGamepadConnectionState(h);
    auto props=SDL_GetGamepadProperties(h);
    auto cap=[&](const char* key){ return SDL_GetBooleanProperty(props,key,false); };
    d.gain=limit(profile.get(L"Vibration",100),150);
    d.force=limit(profile.get(L"Adaptive",75),100);
    d.motion=limit(profile.get(L"Gyro",0),200);
    d.tilt=limit(profile.get(L"Tilt",0),200);
    d.gestures=profile.get(L"Swipes",0)!=0;
    for (int i=0;i<6;i++) d.keys[i]=profile.get(motionKeys[i],fallbackKeys[i])&0xf3ff;
    if (model!=Sixaxis && cap(SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN)) f.features|=Rumble;
    if (profile.get(L"Lights",1) && model!=DS2 &&
        (cap(SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN) || cap(SDL_PROP_GAMEPAD_CAP_PLAYER_LED_BOOLEAN))) f.features|=Led;
    if (SDL_GetNumGamepadTouchpads(h)>0) {
        d.fingers=limit(SDL_GetNumGamepadTouchpadFingers(h,0),2);
        if (d.fingers) f.features|=Touch;
    }
    if (model!=DS2) {
        if (SDL_GamepadHasSensor(h,SDL_SENSOR_GYRO) && SDL_SetGamepadSensorEnabled(h,SDL_SENSOR_GYRO,true)) f.features|=Gyro;
        if (SDL_GamepadHasSensor(h,SDL_SENSOR_ACCEL) && SDL_SetGamepadSensorEnabled(h,SDL_SENSOR_ACCEL,true)) f.features|=Accel;
    }
    if ((model==DS3 || model==Sixaxis || (model==DS2 && (p==0x0268 || p==0x0575))) &&
        SDL_GetNumJoystickAxes(SDL_GetGamepadJoystick(h))==16)
        f.features|=Pressure;
    if (SDL_GamepadHasButton(h,SDL_GAMEPAD_BUTTON_LEFT_PADDLE1)) f.features|=Paddles;
    auto bus=sony::None;
    if (original==model && (model==Sense || model==Edge) && (f.features&(Touch|Gyro|Accel))==(Touch|Gyro|Accel)
            && !SDL_IsJoystickVirtual(id)) bus=sony::busFor(SDL_GetGamepadPath(h),p);
    if (bus!=sony::None) {
        f.features|=PhysicalSense;
        f.connection=bus==sony::Bluetooth ? SDL_JOYSTICK_CONNECTION_WIRELESS : SDL_JOYSTICK_CONNECTION_WIRED;
        if (d.force) f.features|=Adaptive;
        d.wantsBt=bus==sony::Bluetooth && profile.get(L"BluetoothHaptics",1);
        d.wantsPcm=com && bus==sony::Wired && profile.get(L"USBHaptics",1);
        tryPcm(d,now);
    }
    note(L"[%ls] port=%u slot=%d model=%ls link=%ls rumble=%u gyro=%u accel=%u fingers=%u pressure=%u paddles=%u adaptive=%u pcm=%u",
        profile.device,id,index+6,names[model],f.connection==1 ? L"wired" : f.connection==2 ? L"wireless" : L"unknown",
        !!(f.features&Rumble),!!(f.features&Gyro),!!(f.features&Accel),d.fingers,!!(f.features&Pressure),
        !!(f.features&Paddles),!!(f.features&Adaptive),!!(f.features&Audio));
}
static void listPads(DWORD now) {
    int count=0;
    auto ids=SDL_GetGamepads(&count);
    for (int i=0;i<count;i++) attach(ids[i],now);
    SDL_free(ids);
}
static void tick(DWORD now,bool scan) {
    for (auto& d:ports) if (d.handle && !SDL_GamepadConnected(d.handle)) detach(d);
    if (scan) listPads(now);
    fastTimer=false;
    unsigned prefs=options.load();
    if (prefs!=saved && *ini) {
        wchar_t number[24];
        swprintf(number,24,L"%u",prefs);
        if (!WritePrivateProfileStringW(L"Controls",L"Options",number,ini)) note(L"Could not save control settings");
        saved=prefs;
    }
    Pending commands[4];
    AcquireSRWLockShared(&lock);
    memcpy(commands,box.effects,sizeof(commands));
    ReleaseSRWLockShared(&lock);
    bool wantMix=false;
    auto& mix=game_audio::mix;
    if (com && (prefs&(Speaker|pad_api::Headset))) for (int i=0;i<4;i++)
        if ((ports[i].f.features&WirelessPCM) && current(commands[i],ports[i].f.instance,now).seat) wantMix=true;
    if (!wantMix && (mix.pending || mix.client)) mix.close();
    if (wantMix && (!mix.nextTry || now-mix.nextTry>=10000) && !mix.poll()) {
        mix.close();
        mix.nextTry=now;
        note(L"Process-only audio unavailable; no system mix fallback");
    }
    for (int i=0;i<4;i++) {
        Pad& d=ports[i];
        if (!d.handle) continue;
        if (now-d.checkPcm>=5000) tryPcm(d,now);
        sample(d,now);
        output(d,current(commands[i],d.f.instance,now),now);
    }
    AcquireSRWLockExclusive(&lock);
    for (int i=0;i<4;i++) box.frames[i]=ports[i].f;
    box.at=now;
    ReleaseSRWLockExclusive(&lock);
}
static bool files(wchar_t* mappings) {
    wchar_t folder[960];
    DWORD n=GetModuleFileNameW(nullptr,folder,960);
    if (!n || n>=960) return false;
    while (n && folder[n-1]!=L'\\') --n;
    if (!n) return false;
    folder[n]=0;
    swprintf(ini,1024,L"%lsmw3-pads\\pads.ini",folder);
    swprintf(logfile,1024,L"%lsmw3-pads\\pads.log",folder);
    swprintf(mappings,1024,L"%lsmw3-pads\\gamecontrollerdb.txt",folder);
    return true;
}
static DWORD WINAPI run(void*) {
    wchar_t mappings[1024];
    if (!files(mappings)) return 1;
    com=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED,"0");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT,"0");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI,"0");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_XBOX,"0");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS3_SIXAXIS_DRIVER,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS,"1");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        note(L"SDL gamepad init failed: %hs",SDL_GetError());
        if (com) CoUninitialize();
        return 1;
    }
    char utf8[4096];
    if (GetFileAttributesW(mappings)!=INVALID_FILE_ATTRIBUTES &&
        WideCharToMultiByte(CP_UTF8,0,mappings,-1,utf8,sizeof(utf8),nullptr,nullptr))
        note(L"additional mappings: %d",SDL_AddGamepadMappingsFromFile(utf8));
    note(L"MW3Pads ready, SDL=%d",SDL_GetVersion());
    SDL_SetGamepadEventsEnabled(false);
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,2,TIMER_ALL_ACCESS);
    LARGE_INTEGER due{}; due.QuadPart=-40000;
    if (timer && !SetWaitableTimer(timer,&due,4,nullptr,nullptr,FALSE)) { CloseHandle(timer); timer=nullptr; }
    HANDLE handles[]={finish,timer};
    bool fast=false;
    DWORD lastScan=0;
    bool scan=true;
    for (;;) {
        // Explicit joystick updates are thread-safe. Never pump the game's window.
        SDL_UpdateGamepads();
        SDL_Event ev;
        while (SDL_PeepEvents(&ev,1,SDL_GETEVENT,SDL_EVENT_FIRST,SDL_EVENT_LAST)>0)
            if (ev.type==SDL_EVENT_JOYSTICK_ADDED || ev.type==SDL_EVENT_JOYSTICK_REMOVED ||
                ev.type==SDL_EVENT_GAMEPAD_ADDED || ev.type==SDL_EVENT_GAMEPAD_REMOVED ||
                ev.type==SDL_EVENT_GAMEPAD_REMAPPED) scan=true;
        DWORD now=GetTickCount();
        if (now-lastScan>=1500) scan=true;
        tick(now,scan);
        if (timer && fast!=fastTimer) {
            fast=fastTimer;
            due.QuadPart=fast ? -10000 : -40000;
            SetWaitableTimer(timer,&due,fast ? 1 : 4,nullptr,nullptr,FALSE);
        }
        if (scan) lastScan=now;
        scan=false;
        if (WaitForMultipleObjects(timer ? 2 : 1,handles,FALSE,timer ? INFINITE : 4)==WAIT_OBJECT_0) break;
    }
    if (timer) CloseHandle(timer);
    for (auto& d:ports) detach(d);
    game_audio::mix.close();
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    if (com) CoUninitialize();
    return 0;
}
}
extern "C" __declspec(dllexport) unsigned __cdecl MW3Pads(unsigned op,unsigned port,void* data) {
    if (op==Settings) return options.load();
    if (op==Toggle && port && port<=Gestures && !(port&(port-1))) {
        auto value=options.load();
        while (!options.compare_exchange_weak(value,change(value,port))) {}
        return options.load();
    }
    if (op==Start && port==abi) {
        if (worker) return abi;
        wchar_t mappings[1024];
        if (!files(mappings)) return 0;
        unsigned defaults=Defaults;
        if (GetPrivateProfileIntW(L"Default",L"Gyro",0,ini)) defaults|=AimGyro;
        if (GetPrivateProfileIntW(L"Default",L"Swipes",0,ini)) defaults|=Gestures;
        saved=GetPrivateProfileIntW(L"Controls",L"Options",defaults,ini)&255;
        if (saved&pad_api::Headset) saved&=~Speaker;
        options.store(saved);
        finish=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if (!finish) return 0;
        worker=CreateThread(nullptr,0,run,nullptr,0,nullptr);
        if (!worker) { CloseHandle(finish); finish=nullptr; return 0; }
        return abi;
    }
    if (op==Read && port==abi && data) {
        unsigned mask=0;
        AcquireSRWLockShared(&lock);
        if (GetTickCount()-box.at<250) {
            memcpy(data,box.frames,sizeof(box.frames));
            for (int i=0;i<4;i++) if (box.frames[i].instance) mask|=1u<<i;
        }
        ReleaseSRWLockShared(&lock);
        return mask;
    }
    if (op==Write && port<4 && data) {
        auto out=*static_cast<Output*>(data);
        AcquireSRWLockExclusive(&lock);
        bool valid=out.instance && out.instance==box.frames[port].instance && out.seat<=2;
        if (valid) box.effects[port]={out,GetTickCount()};
        ReleaseSRWLockExclusive(&lock);
        return valid;
    }
    if (op==Shutdown && worker) {
        SetEvent(finish);
        if (WaitForSingleObject(worker,3000)!=WAIT_OBJECT_0) return 0;
        CloseHandle(worker); CloseHandle(finish); worker=finish=nullptr;
        box={};
        return 1;
    }
    return 0;
}
