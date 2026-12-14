#include "bridge.cpp"
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s (%s)\n",__LINE__,#x,SDL_GetError()); exit(1); } } while (0)
struct Sink { int count; unsigned motors; Effects packet; };
static SDL_JoystickID simulate(Sink& sink,unsigned pid) {
    SDL_VirtualJoystickDesc desc{};
    SDL_INIT_INTERFACE(&desc);
    desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id=0x054c;
    desc.product_id=pid;
    desc.name=pid==0x0df2 ? "Virtual DualSense Edge" : "Virtual DualShock 4";
    desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    desc.userdata=&sink;
    SDL_VirtualJoystickTouchpadDesc touch{2,{}};
    desc.touchpads=&touch;
    desc.ntouchpads=1;
    SDL_VirtualJoystickSensorDesc sensors[]={{SDL_SENSOR_GYRO,250},{SDL_SENSOR_ACCEL,250}};
    desc.sensors=sensors;
    desc.nsensors=2;
    desc.SetSensorsEnabled=[](void*,bool){return true;};
    desc.SendEffect=[](void* p,const void* data,int n) {
        if (n!=47) return false;
        auto& sink=*static_cast<Sink*>(p);
        memcpy(&sink.packet,data,n); ++sink.count;
        return true;
    };
    desc.Rumble=[](void* p,Uint16 l,Uint16 r) {
        static_cast<Sink*>(p)->motors=l|(unsigned(r)<<16);
        return true;
    };
    auto id=SDL_AttachVirtualJoystick(&desc);
    CHECK(id);
    return id;
}
static void audioTest() {
    Pcm p{};
    WAVEFORMATEXTENSIBLE w{};
    w.Format.wFormatTag=WAVE_FORMAT_EXTENSIBLE;
    w.Format.cbSize=22; w.Format.nSamplesPerSec=48000; w.Format.nChannels=4;
    w.Format.wBitsPerSample=32; w.Format.nBlockAlign=16;
    w.SubFormat=KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    CHECK(!p.format(&w.Format));
    w.dwChannelMask=KSAUDIO_SPEAKER_QUAD;
    p.encoding=p.format(&w.Format);
    CHECK(p.encoding==1);
    float buffer[480*4];
    p.synth((BYTE*)buffer,480,0xffffffff);
    for (int i=0;i<480;i++) {
        CHECK(!buffer[i*4] && !buffer[i*4+1]);
        CHECK(fabsf(buffer[i*4+2])<.53f && fabsf(buffer[i*4+3])<.53f);
    }
    CHECK(buffer[100*4+2] && buffer[100*4+3]);
    for (int i=0;i<4;i++) p.synth((BYTE*)buffer,480,0);
    CHECK(!buffer[479*4+2] && !buffer[479*4+3]);
    w.Format.wBitsPerSample=16; w.Format.nBlockAlign=8; w.SubFormat=KSDATAFORMAT_SUBTYPE_PCM;
    p.encoding=p.format(&w.Format);
    CHECK(p.encoding==2);
    short frames[480*4];
    p.synth((BYTE*)frames,480,0xffffffff);
    CHECK(!frames[0] && !frames[1] && frames[2] && frames[3]);
    w.Format.nChannels=2;
    CHECK(!p.format(&w.Format));
    puts("PASS: USB quad routing, silent front, stereo rejection and decay");
}
static void wirelessTest() {
    sony::Wireless pad{};
    sony::Packet p{};
    pad.render(p,0);
    CHECK(p.size==142 && p.bytes[0]==0x32 && p.bytes[11]==0x92 && p.bytes[12]==64);
    unsigned stored;
    memcpy(&stored,p.bytes+138,4);
    CHECK(stored==0x26e20c96u); // independent zlib CRC including 0xA2 prefix
    pad.render(p,65535);
    int peak=0;
    for (int i=0;i<32;i++) {
        CHECK(p.bytes[14+2*i]==0);
        peak|=p.bytes[13+2*i];
    }
    CHECK(peak && p.bytes[10]==1);
    for (int i=0;i<4;i++) pad.render(p,0);
    for (int i=0;i<64;i++) CHECK(!p.bytes[13+i]);
    p.route(3,true);
    CHECK(p.bytes[2]==0x90 && p.bytes[11]==0x20 && !(p.bytes[5]&2));
    short samples[1024],decoded[960];
    for (int i=0;i<1024;i++) samples[i]=(short)(10000*sinf(i*.062f));
    int error;
    auto* decoder=opus_decoder_create(48000,2,&error);
    CHECK(decoder);
    for (int headset=0;headset<=1;headset++) {
        CHECK(pad.encode(p,samples,headset));
        CHECK(p.size==334 && p.bytes[0]==0x35 && p.bytes[11]==(headset?0x96:0x93) && p.bytes[12]==200);
        CHECK(opus_decode(decoder,p.bytes+13,200,decoded,480,0)==480);
        peak=0;
        for (auto x:decoded) peak|=x;
        CHECK(peak);
        memcpy(&stored,p.bytes+330,4);
        CHECK(stored==sony::crc(p.bytes,330));
    }
    opus_decoder_destroy(decoder);
    pad.close();
    auto& mix=game_audio::mix;
    memcpy(mix.ring,samples,sizeof(samples));
    mix.head=512;
    unsigned a=0,b=0;
    short block[1024];
    CHECK(mix.read(a,block,512) && !b && block[28]==samples[28]/2);
    CHECK(mix.read(b,block,512) && a==b && !mix.read(a,block,512));
    CHECK(!block[56] && a==512);
    mix.close();
    CHECK(!sony::busFor(nullptr,0x0ce6) && !sony::busFor("virtual",0x0df2));
    CHECK(change(Speaker,pad_api::Headset)==pad_api::Headset);
    CHECK(change(pad_api::Headset,Speaker)==Speaker);
    CHECK(light({1,1,0,100<<16},0)!=light({1,2,0,100<<16},0));
    CHECK(light({1,1,0,0xff000000},0)==0xf00a06);
    CHECK(light({1,2,0,10<<16},0)!=light({1,2,0,10<<16},256) && !light({},0));
    puts("PASS: Bluetooth PCM, Opus stereo round trip, route flags, CRC, independent cursors and lightbar");
}
int main(int argc,char** argv) {
    if (argc==2 && !strcmp(argv[1],"--loopback")) {
        CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
        // No children, game, desktop audio or input device in this test.
        auto& mix=game_audio::mix;
        for (unsigned i=0;i<300 && !mix.stream;i++) {
            CHECK(mix.poll());
            Sleep(10);
        }
        CHECK(mix.stream);
        mix.close();
        CoUninitialize();
        puts("PASS: Windows process-only WASAPI loopback opened for padtest");
        return 0;
    }
    wirelessTest();
    USB_DEVICE_DESCRIPTOR descriptor{};
    descriptor.idVendor=0x054c; descriptor.idProduct=0x0268; descriptor.bMaxPacketSize0=8;
    CHECK(adapter::classicDescriptor(descriptor));
    descriptor.bMaxPacketSize0=64;
    CHECK(!adapter::classicDescriptor(descriptor));
    CHECK(classify(0x054c,0x0268,"SIXAXIS")==Sixaxis);
    CHECK(classify(0x054c,0x0268,nullptr)==DS3);
    CHECK(classify(0x054c,0x05c4,nullptr)==DS4);
    CHECK(classify(0x054c,0x09cc,nullptr)==DS4v2);
    CHECK(classify(0x054c,0x0ba0,nullptr)==DS4Adapter);
    CHECK(classify(0x054c,0x0ce6,nullptr)==Sense);
    CHECK(classify(0x054c,0x0df2,nullptr)==Edge);
    CHECK(classify(0x0810,0x0003,nullptr)==DS2 && classify(0x2563,0x0575,nullptr)==DS2);
    CHECK(!classify(0x045e,0x028e,"Xbox") && !classify(0x054c,0x4321,"unknown"));
    CHECK(!current({{32,2,123,0},0xffffffffu-100},32,51).seat);
    CHECK(current({{32,2,123,0},0xffffffffu-100},32,1).seat==2);
    CHECK(analog(-32768)==0 && analog(32767)==255 && saturate(32768)==32767);
    puts("PASS: controller families, signed axes, timers and wraparound");
    audioTest();
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    CHECK(SDL_InitSubSystem(SDL_INIT_GAMEPAD));
    SDL_SetGamepadEventsEnabled(false);
    Sink s1{},s2{};
    auto a=simulate(s1,0x0df2),b=simulate(s2,0x09cc);
    SDL_UpdateGamepads();
    DWORD now=GetTickCount();
    // Attach only the simulated IDs. Never send test output to real hardware.
    attach(a,now); attach(b,now);
    auto& d=ports[0]; auto& other=ports[1];
    CHECK(d.handle && other.handle && d.f.model==Edge && other.f.model==DS4v2);
    SDL_Joystick* first=SDL_GetGamepadJoystick(d.handle);
    SDL_Joystick* second=SDL_GetGamepadJoystick(other.handle);
    CHECK(SDL_SetJoystickVirtualButton(first,SDL_GAMEPAD_BUTTON_LEFT_PADDLE1,true));
    CHECK(SDL_SetJoystickVirtualButton(second,SDL_GAMEPAD_BUTTON_WEST,true));
    CHECK(SDL_SetJoystickVirtualAxis(first,SDL_GAMEPAD_AXIS_LEFTY,-32768));
    CHECK(SDL_SetJoystickVirtualAxis(first,SDL_GAMEPAD_AXIS_LEFT_TRIGGER,32767));
    CHECK(SDL_SetJoystickVirtualTouchpad(first,0,0,true,.2f,.3f,.5f));
    CHECK(SDL_SetJoystickVirtualTouchpad(first,0,1,true,.4f,.7f,.5f));
    float gy[]={1,-1,0},acc[]={0,9.81f,0};
    d.motion=100;
    CHECK(SDL_SendJoystickVirtualSensorData(first,SDL_SENSOR_GYRO,1,gy,3));
    CHECK(SDL_SendJoystickVirtualSensorData(first,SDL_SENSOR_ACCEL,1,acc,3));
    SDL_UpdateGamepads();
    tick(GetTickCount(),false);
    Frame frames[4]{};
    CHECK(MW3Pads(Read,abi,frames)==3);
    CHECK(frames[0].pad.buttons==0x2000 && frames[1].pad.buttons==0x4000);
    CHECK(frames[0].pad.leftY==32767 && frames[0].pad.leftTrigger==255);
    CHECK(frames[0].fingers[1].down && frames[0].fingers[0].x==.2f);
    CHECK(frames[0].acceleration[1]>9 && frames[0].gyro[0]==1);
    CHECK(frames[0].pad.rightX>7800 && frames[0].pad.rightY>7800 && !frames[1].pad.rightX);
    puts("PASS: simultaneous Edge and DS4, rear button, both touches, gyro and accelerometer");
    CHECK(!(d.f.features&(PhysicalSense|Adaptive|WirelessPCM)));
    d.f.features|=Adaptive; // simulated output only, never auto-enable on a virtual ID
    Output cmd{a,2,0x90101234,34000};
    CHECK(!MW3Pads(Write,1,&cmd));
    CHECK(MW3Pads(Write,0,&cmd));
    tick(GetTickCount(),false);
    CHECK(s1.motors==cmd.motors && !s2.motors && !s2.count);
    CHECK(s1.packet.bytes[0]==12 && s1.packet.bytes[10]==1 && s1.packet.bytes[21]==1);
    CHECK(MW3Pads(Toggle,Vibration,nullptr)==(Defaults^Vibration));
    tick(GetTickCount(),false);
    CHECK(!s1.motors && d.trigger);
    CHECK(MW3Pads(Toggle,Triggers,nullptr)==(Defaults^Vibration^Triggers));
    tick(GetTickCount(),false);
    CHECK(!d.trigger);
    MW3Pads(Toggle,Triggers,nullptr);
    MW3Pads(Toggle,Vibration,nullptr);
    CHECK(MW3Pads(Settings,0,nullptr)==Defaults);
    tick(GetTickCount(),false);
    CHECK(d.trigger && s1.motors==cmd.motors);
    tick(GetTickCount()+155,false);
    CHECK(!s1.motors && s1.packet.bytes[10]==5 && s1.packet.bytes[21]==5);
    puts("PASS: feedback seat, trigger enable and release, stale request watchdog");
    CHECK(SDL_DetachVirtualJoystick(a));
    SDL_UpdateGamepads();
    tick(GetTickCount(),false);
    CHECK(MW3Pads(Read,abi,frames)==2 && frames[1].instance==b && !MW3Pads(Write,0,&cmd));
    a=simulate(s1,0x0df2);
    SDL_UpdateGamepads();
    attach(a,GetTickCount());
    tick(GetTickCount(),false);
    CHECK(MW3Pads(Read,abi,frames)==3 && frames[0].instance==a && !MW3Pads(Write,0,&cmd));
    CHECK(!s1.motors && !ports[0].trigger);
    detach(d); detach(other);
    SDL_DetachVirtualJoystick(a); SDL_DetachVirtualJoystick(b);
    // Start a new session without the old Edge port reservation.
    for (auto& id:reservations) id=0;
    a=simulate(s1,0x09cc); b=simulate(s2,0x09cc);
    SDL_UpdateGamepads();
    attach(a,now); attach(b,now);
    CHECK(a!=b && d.handle && other.handle && d.f.model==DS4v2 && other.f.model==DS4v2);
    first=SDL_GetGamepadJoystick(d.handle);
    second=SDL_GetGamepadJoystick(other.handle);
    CHECK(SDL_SetJoystickVirtualAxis(first,SDL_GAMEPAD_AXIS_LEFTY,-32768));
    CHECK(SDL_SetJoystickVirtualAxis(second,SDL_GAMEPAD_AXIS_LEFTY,32767));
    SDL_UpdateGamepads();
    tick(GetTickCount(),false);
    CHECK(MW3Pads(Read,abi,frames)==3 && frames[0].instance!=frames[1].instance);
    CHECK(frames[0].pad.leftY>32000 && frames[1].pad.leftY< -32000);
    const auto kept=frames[1].instance;
    CHECK(SDL_DetachVirtualJoystick(frames[0].instance));
    SDL_UpdateGamepads();
    tick(GetTickCount(),false);
    CHECK(MW3Pads(Read,abi,frames)==2 && frames[1].instance==kept);
    detach(other);
    SDL_DetachVirtualJoystick(kept);
    puts("PASS: two identical DS4 pads, separate sticks, stable surviving instance");
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    puts("PASS: hotplug, surviving seat, no stale effects on rejoin");
}
