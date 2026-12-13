#pragma once
// C ABI. No Win32, SDL or runtime dependencies in the game-side translation unit.
namespace pad_api {
constexpr unsigned abi=0x50530001;
enum Request : unsigned { Start, Read, Write, Shutdown, Settings, Toggle };
enum Option : unsigned {
    Vibration=1, Lightbar=2, Triggers=4, Haptics=8, Speaker=16, Headset=32, AimGyro=64, Gestures=128,
    Defaults=Vibration|Lightbar|Triggers|Haptics
};
constexpr unsigned PhysicalSense=512, WirelessPCM=1024;
enum Model : unsigned { Unknown, DS2, Sixaxis, DS3, DS4, DS4v2, DS4Adapter, Sense, Edge };
struct Input {
    unsigned packet;
    unsigned short buttons;
    unsigned char leftTrigger, rightTrigger;
    short leftX, leftY, rightX, rightY;
};
struct Finger { float x,y,pressure; unsigned down; };
struct Frame {
    Input pad;
    unsigned instance, model, vendor, product, connection, features;
    int battery;
    float gyro[3], acceleration[3];
    Finger fingers[2];
    unsigned extras;
    unsigned char pressure[10],reserved[2];
};
struct Output {
    // pulse packs force (16), health (8) and impact (8). No pointers across threads.
    unsigned instance, seat, motors, pulse;
};
using Driver=unsigned (__attribute__((cdecl)) *)(unsigned,unsigned,void*);
static_assert(sizeof(Input)==16 && sizeof(Frame)==116 && sizeof(Output)==16);
}
