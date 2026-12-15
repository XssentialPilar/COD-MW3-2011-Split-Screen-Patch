// Unified native input engine for MW3 Native Split Screen:
// - XInput, PlayStation via the optional native SDL3 bridge, and legacy WinMM
// - Hardware-accurate RawInput VID/PID + "IG_" XInput deduplication (zero double-polling / zero P1<->P2 cross-talk)
// - Native Player 1 controller support across ALL Menus, Solo, Campaign & Split Screen
// - Completely decoupled Player 2 input (Gamepad or NumLock-immune Keyboard without ever bleeding into P1)

#include "split_local_menu.h"
#include "../pads/pad_api.h"
using U32 = unsigned int;
using U16 = unsigned short;
using U8 = unsigned char;
using I32 = int;
using Module = void*;

extern "C" void* memset(void* dst, int v, unsigned int n) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    while (n--) *d++ = static_cast<unsigned char>(v);
    return dst;
}
extern "C" void* memcpy(void* dst, const void* src, unsigned int n) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    const unsigned char* s = static_cast<const unsigned char*>(src);
    while (n--) *d++ = *s++;
    return dst;
}

using PadState=pad_api::Input;
static_assert(sizeof(PadState) == 16);

struct JoyInfoEx {
    U32 dwSize, dwFlags, dwXpos, dwYpos, dwZpos, dwRpos, dwUpos, dwVpos;
    U32 dwButtons, dwButtonNumber, dwPOV, dwReserved1, dwReserved2;
};
static_assert(sizeof(JoyInfoEx) == 52);

struct JoyCapsA {
    U16 wMid, wPid;
    char szPname[32];
    U32 wXmin, wXmax, wYmin, wYmax, wZmin, wZmax;
    U32 wNumButtons, wPeriodMin, wPeriodMax;
    U32 wRmin, wRmax, wUmin, wUmax, wVmin, wVmax;
    U32 wCaps, wMaxAxes, wNumAxes, wMaxButtons;
    char szRegKey[32];
    char szOEMVxD[260];
};
static_assert(sizeof(JoyCapsA) == 404);

struct RawInputDevListItem {
    void* hDevice;
    U32 dwType;
};
static_assert(sizeof(RawInputDevListItem) == 8);

struct RidDeviceInfo {
    U32 cbSize;
    U32 dwType;
    union {
        struct {
            U32 dwVendorId;
            U32 dwProductId;
            U32 dwVersionNumber;
            U16 usUsagePage;
            U16 usUsage;
        } hid;
        U32 raw[6];
    };
};
static_assert(sizeof(RidDeviceInfo) == 32);

using GetPadState = U32 (__attribute__((stdcall)) *)(U32, PadState*);
using GetKeyStateFn = short (__attribute__((stdcall)) *)(int);
using GetWindowProcess = U32 (__attribute__((stdcall)) *)(void*, U32*);
using JoyGetPosExFn = U32 (__attribute__((stdcall)) *)(U32, JoyInfoEx*);
using JoyGetDevCapsAFn = U32 (__attribute__((stdcall)) *)(U32, JoyCapsA*, U32);
using GetRawDevListFn = U32 (__attribute__((stdcall)) *)(RawInputDevListItem*, U32*, U32);
using GetRawDevInfoAFn = U32 (__attribute__((stdcall)) *)(void*, U32, void*, U32*);
using GetTickCountFn = U32 (__attribute__((stdcall)) *)();
using SysQueEventFn = void (__cdecl *)(U32, U32, U32, U32, U32, void*);

// Persistent state stored at GUEST_INPUT_STATE (240 bytes reserved in .iw5in)
struct GuestInput {
    GetPadState getPadState;              // +0
    GetKeyStateFn getKeyState;            // +4
    GetWindowProcess getWindowProcess;    // +8
    U32 initialized;                      // +12
    U32 padSlot;                          // +16 (1..4 = XInput 0..3, 6..9 = PlayStation/DInput 0..3)
    U32 source;                           // +20 (0=none, 1=gamepad, 2=keyboard, 3=synthetic)
    U32 prevButtons;                      // +24
    U32 stance;                           // +28
    U32 stanceHoldMs;                     // +32
    U32 targetWeapon;                     // +36
    U32 switchHoldMs;                     // +40
    U32 fromMenu;                         // +44
    JoyGetPosExFn joyGetPosEx;            // +48
    JoyGetDevCapsAFn joyGetDevCapsA;      // +52
    U32 p1PadSlot;                        // +56
    U32 p1PrevButtons;                    // +60
    U32 p1Stance;                         // +64
    U32 p1StanceHoldMs;                   // +68
    U32 p1TargetWeapon;                   // +72
    U32 p1SwitchHoldMs;                   // +76
    U32 p1MenuPrevNav;                    // +80
    U32 p1MenuRepeatMs;                   // +84
    U32 joyIsSonyMask;                    // +88  (bits 0..7 for joy 0..7)
    U32 joyIsXInputMask;                  // +92  (bits 0..7 for joy 0..7)
    U32 joyCapsScanned;                   // +96
    // Extended driver state (offset +100..+239)
    GetRawDevListFn getRawDevList;        // +100
    GetRawDevInfoAFn getRawDevInfo;       // +104
    GetTickCountFn getTickCount;          // +108
    U32 lastScanTick;                     // +112
    U32 connectedMask;                    // +116 (bits 0..3 = XInput 0..3, bits 4..7 = joy 0..3)
    U32 rawXInputCount;                   // +120
    U32 rawSonyCount;                     // +124
    U32 joySonyPid[4];                    // +128..+143
    U32 joyTriggerCalMask;                // +144 (bits 0..3 calibrated rest triggers)
    U16 joyL2Idle[4];                     // +148..+155
    U16 joyR2Idle[4];                     // +156..+163
    U32 menuLastPollTick;                 // +164
    U32 menuPrevButtons;                  // +168
    U32 p2NumScanMask;                    // +172 (scancode bits 0x47..0x53 + 0x37 for NumLock-immune keys)
    U32 menuLastResult;                   // +176 (cached packed connected/confirm/back mask)
    U32 lastFocusTick;                    // +180
    U32 cachedFocused;                    // +184
    U32 guestCommandOwner;                // +188: physical slot, keyboard or synthetic
    U32 hostCommandOwner;                 // +192: physical slot supplying the last command
    U32 resumeMenuNav;                    // +196: consume buttons held across a focus change
    U32 p2ArrowMask;                      // +200: extended arrows, bits in VK_LEFT..VK_DOWN order
    U32 keyPresses; // Gameplay edges that occurred between two guest commands.
    U32 rightCtrlDown;
    U32 menuInputSeat;
    U32 guestPauseSlot;
    U32 guestPauseRequestedAt;
    U32 guestPauseVisible;
    U32 guestStartDown;
    U32 armoryHeld; // Gameplay buttons held across the last guest UI poll.
    U32 menuGesture; // Host navigation and slot, plus unassigned join-pad activity.
};
static_assert(__builtin_offsetof(GuestInput,menuGesture)==SPLIT_MENU_GESTURE);
static_assert(__builtin_offsetof(GuestInput,joyIsSonyMask)==88);
static_assert(__builtin_offsetof(GuestInput,joySonyPid)==128);
static_assert(__builtin_offsetof(GuestInput,guestPauseSlot)==SPLIT_PAUSE_REQUEST);
static_assert(sizeof(GuestInput) <= 240);

struct Command {
    U32 time;
    U32 buttons;
    U32 pitch, yaw, roll;
    U32 weapon, offhand;
    signed char forward, right;
};
static_assert(__builtin_offsetof(Command, forward) == 0x1c);

namespace {

template<class T> T importFn(U32 address) {
    return *reinterpret_cast<T*>(address);
}

bool containsIgnoreCase(const char* hay, const char* needle) {
    if (!hay || !needle) return false;
    for (U32 i = 0; hay[i]; ++i) {
        U32 j = 0;
        while (needle[j]) {
            char a = hay[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + 32);
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + 32);
            if (a != b) break;
            ++j;
        }
        if (!needle[j]) return true;
    }
    return false;
}

U32 nowTicks(const GuestInput& input) {
    return input.getTickCount ? input.getTickCount() : *reinterpret_cast<const U32*>(0x1CE2308u);
}

#include "split_native_pads.hpp"
#include "split_feedback.hpp"
void initialize(GuestInput& input) {
    using GetModule = Module (__attribute__((stdcall)) *)(const wchar_t*);
    using GetAddress = void* (__attribute__((stdcall)) *)(Module, const char*);
    using LoadLibraryExW = Module (__attribute__((stdcall)) *)(const wchar_t*, void*, U32);
    using LoadLibraryA = Module (__attribute__((stdcall)) *)(const char*);
    const auto getModule = importFn<GetModule>(0x7e211c);
    const auto getAddress = importFn<GetAddress>(0x7e228c);
    const auto loadA = importFn<LoadLibraryA>(0x7e2184);

    if (const auto user = getModule(L"user32.dll")) {
        input.getKeyState = reinterpret_cast<GetKeyStateFn>(getAddress(user, "GetAsyncKeyState"));
        input.getWindowProcess = reinterpret_cast<GetWindowProcess>(
            getAddress(user, "GetWindowThreadProcessId"));
        input.getRawDevList = reinterpret_cast<GetRawDevListFn>(getAddress(user, "GetRawInputDeviceList"));
        input.getRawDevInfo = reinterpret_cast<GetRawDevInfoAFn>(getAddress(user, "GetRawInputDeviceInfoA"));
    }
    if (const auto kernel = getModule(L"kernel32.dll")) {
        input.getTickCount = reinterpret_cast<GetTickCountFn>(getAddress(kernel, "GetTickCount"));
        const auto loadEx = reinterpret_cast<LoadLibraryExW>(getAddress(kernel, "LoadLibraryExW"));
#if MENU_DATA_ADDRESS
        native_ps::load(kernel,getAddress,loadEx);
#endif
        const wchar_t* libraries[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const auto* name : libraries) {
            Module module = loadEx ? loadEx(name, nullptr, 0x800) : nullptr;
            if (module) {
                input.getPadState = reinterpret_cast<GetPadState>(getAddress(module, "XInputGetState"));
                if (input.getPadState) {
#if MENU_DATA_ADDRESS
                    feedback::state().send=reinterpret_cast<feedback::SetState>(getAddress(module,"XInputSetState"));
#endif
                    break;
                }
            }
        }
    }
    if (loadA) {
        if (const auto winmm = loadA("winmm.dll")) {
            input.joyGetPosEx = reinterpret_cast<JoyGetPosExFn>(getAddress(winmm, "joyGetPosEx"));
            input.joyGetDevCapsA = reinterpret_cast<JoyGetDevCapsAFn>(getAddress(winmm, "joyGetDevCapsA"));
        }
    }
    input.initialized = 1;
}

// Inspect RawInput HID descriptors + XInput + winmm at most once per 1000ms.
// Zero per-frame stalls on disconnected USB slots and exact XInput<->winmm deduplication.
void scanDevices(GuestInput& input, U32 now) {
    U32 rawGamepads = 0, rawXInput = 0, rawSony = 0;
    U32 xVidPid[8] = {};
    U32 xVidPidCount = 0;
    U32 sonyProduct = 0;

    if (input.getRawDevList && input.getRawDevInfo) {
        RawInputDevListItem devs[32]{};
        U32 num = 32u;
        const U32 res = input.getRawDevList(devs, &num, sizeof(RawInputDevListItem));
        if (res != 0xFFFFFFFFu) {
            if (num > 32u) num = 32u;
            for (U32 i = 0; i < num; ++i) {
                if (devs[i].dwType != 2u || !devs[i].hDevice) continue; // RIM_TYPEHID == 2
                RidDeviceInfo info{};
                info.cbSize = sizeof(RidDeviceInfo);
                U32 sz = sizeof(RidDeviceInfo);
                if (input.getRawDevInfo(devs[i].hDevice, 0x2000000Bu, &info, &sz) == 0xFFFFFFFFu) continue;
                if (info.hid.usUsagePage != 1u || (info.hid.usUsage != 4u && info.hid.usUsage != 5u)) continue;

                ++rawGamepads;
                char devName[256]{};
                U32 nameLen = sizeof(devName) - 1u;
                bool isIG = false;
                if (input.getRawDevInfo(devs[i].hDevice, 0x20000007u, devName, &nameLen) != 0xFFFFFFFFu) {
                    isIG = containsIgnoreCase(devName, "ig_");
                }
                if (isIG) {
                    ++rawXInput;
                    if (xVidPidCount < 8u) {
                        xVidPid[xVidPidCount++] = (info.hid.dwVendorId << 16) | (info.hid.dwProductId & 0xFFFFu);
                    }
                } else if (info.hid.dwVendorId == 0x054Cu) {
                    ++rawSony;
                    sonyProduct = info.hid.dwProductId;
                }
            }
        }
    }

    input.rawXInputCount = rawXInput;
    input.rawSonyCount = rawSony;

    // Probe active XInput slots 0..3 -> bits 0..3 of connectedMask
    U32 mask = 0;
    U32 xinputCount = 0;
    for (U32 i = 0; input.getPadState && i < 4u; ++i) {
        PadState tmp{};
        if (input.getPadState(i, &tmp) == 0) {
            mask |= (1u << i);
            ++xinputCount;
        }
    }

    // Probe winmm slots 0..3 -> bits 4..7 of connectedMask (non-XInput only!)
    input.joyIsSonyMask = 0;
    input.joyIsXInputMask = 0;
    U32 anonymousPads = 0;
    for (U32 j = 0; input.joyGetDevCapsA && input.joyGetPosEx && j < 4u; ++j) {
        JoyCapsA caps{};
        if (input.joyGetDevCapsA(j, &caps, sizeof(caps)) != 0) {
            input.joyTriggerCalMask &= ~(1u << j);
            continue;
        }
        const U32 vp = (static_cast<U32>(caps.wMid) << 16) | static_cast<U32>(caps.wPid);
#if MENU_DATA_ADDRESS
        native_ps::state().vp[j]=vp;
#endif
        bool matchesRawIG = false;
        for (U32 k = 0; k < xVidPidCount; ++k) {
            if (xVidPid[k] == vp) { matchesRawIG = true; break; }
        }
        const bool isExplicitSony = (caps.wMid == 0x054Cu) ||
            containsIgnoreCase(caps.szPname, "wireless controller") ||
            containsIgnoreCase(caps.szPname, "dualsense") ||
            containsIgnoreCase(caps.szPname, "dualshock") ||
            containsIgnoreCase(caps.szPname, "playstation");
        const bool isExplicitXInput = (caps.wMid == 0x045Eu) || matchesRawIG ||
            containsIgnoreCase(caps.szPname, "xbox") ||
            containsIgnoreCase(caps.szPname, "xinput") ||
            containsIgnoreCase(caps.szPname, "x360") ||
            (!isExplicitSony && xinputCount > 0u && rawGamepads > 0u && rawGamepads <= rawXInput && rawSony == 0u);

        if (xinputCount && isExplicitXInput) {
            input.joyIsXInputMask |= (1u << j);
            continue;
        }

        // Verify the controller actually reports live position before marking connected
        JoyInfoEx ji{};
        ji.dwSize = sizeof(ji);
        ji.dwFlags = 0x000000FFu;
        if (input.joyGetPosEx(j, &ji) != 0) {
            input.joyTriggerCalMask &= ~(1u << j);
            continue;
        }
        mask |= (1u << (4u + j));
        if (isExplicitSony) {
            input.joyIsSonyMask |= (1u << j);
            const bool namedDS3 = containsIgnoreCase(caps.szPname,"dualshock 3") ||
                                  containsIgnoreCase(caps.szPname,"playstation(r)3");
            const bool sense=containsIgnoreCase(caps.szPname,"dualsense");
            input.joySonyPid[j] = caps.wMid==0x054Cu && caps.wPid ? caps.wPid :
                                  namedDS3 ? 0x0268u : sense ? 0x0ce6u :
                                  rawSony==1u ? sonyProduct : 0u;
        } else {
            input.joySonyPid[j] = 0u;
            if (caps.wMid <= 1u && caps.wNumButtons >= 10u && caps.wNumAxes >= 4u)
                anonymousPads |= 1u << j;
        }
    }
    // Legacy WinMM sometimes supplies only a driver name. Associate a raw
    // product only when there is exactly one possible physical device and slot.
    const U32 winmm = mask >> 4;
    if (rawSony == 1u && rawGamepads == rawXInput + 1u && winmm && !(winmm & (winmm-1)) &&
        anonymousPads == winmm) {
        input.joyIsSonyMask |= winmm;
        input.joySonyPid[__builtin_ctz(winmm)] = sonyProduct;
    }
    input.connectedMask = mask;
#if MENU_DATA_ADDRESS
    native_ps::remember(input);
#endif
    input.joyCapsScanned = 1;
    input.lastScanTick = now;
}

void ensureFreshDevices(GuestInput& input) {
    const U32 now = nowTicks(input);
    if (!input.joyCapsScanned || (now - input.lastScanTick >= 1000u)) {
        scanDevices(input, now);
    }
#if MENU_DATA_ADDRESS
    native_ps::refresh(input);
    // Never enumerate HID devices in a per-frame input loop. Probe just
    // one vacant XInput port per interval between full device refreshes.
    auto& poll=feedback::dynamics();
    if (input.getPadState && now-input.lastScanTick>=32 && now-poll.probeTick>=32 &&
        (input.connectedMask&15u)!=15u) {
        poll.probeTick=now;
        do { poll.port=(poll.port+1)&3u; } while (input.connectedMask&(1u<<poll.port));
        PadState pad{};
        if (!input.getPadState(poll.port,&pad)) input.connectedMask|=1u<<poll.port;
    }
#endif
}

bool gameHasFocus(GuestInput& input) {
    const U32 now = nowTicks(input);
    if (input.lastFocusTick && (now - input.lastFocusTick) < 12u) {
        return input.cachedFocused != 0u;
    }
    using GetForeground = void* (__attribute__((stdcall)) *)();
    using GetProcess = U32 (__attribute__((stdcall)) *)();
    U32 owner = 0;
    const auto window = importFn<GetForeground>(0x7e2364)();
    const bool ok = window && input.getWindowProcess && input.getWindowProcess(window, &owner) &&
                    owner == importFn<GetProcess>(0x7e2280)();
    input.lastFocusTick = now ? now : 1u;
    input.cachedFocused = ok ? 1u : 0u;
    return ok;
}

short normJoyAxis(U32 v, bool invert) {
    I32 centered = static_cast<I32>(v) - 32768;
    if (invert) centered = -centered;
    if (centered > 32767) centered = 32767;
    if (centered < -32768) centered = -32768;
    return static_cast<short>(centered);
}

U8 evalCalibratedTrigger(U32 rawPos, U16 idleBase, bool digitalPressed) {
    if (digitalPressed) return 255u;
    const I32 diff = static_cast<I32>(rawPos & 0xFFFFu) - static_cast<I32>(idleBase);
    const I32 adiff = diff < 0 ? -diff : diff;
    if (adiff < 6000) return 0u;
    // Triggers on USB/BT Sony & DirectInput controllers count upward from rest toward 65535
    if (diff > 0) {
        const I32 span = 65535 - static_cast<I32>(idleBase);
        if (span > 4096) {
            const I32 scaled = (diff * 255) / span;
            return static_cast<U8>(scaled > 255 ? 255 : scaled);
        }
    }
    return static_cast<U8>(adiff > 65535 ? 255 : (adiff >> 8));
}

bool pollDirectInputPad(GuestInput& input, U32 joyIdx, PadState& out) {
    if (!input.joyGetPosEx || joyIdx >= 4u) return false;
    if (!(input.connectedMask & (1u << (4u + joyIdx)))) return false;

    JoyInfoEx ji{};
    ji.dwSize = sizeof(ji);
    ji.dwFlags = 0x000000FFu; // JOY_RETURNALL
    if (input.joyGetPosEx(joyIdx, &ji) != 0) {
        input.connectedMask &= ~(1u << (4u + joyIdx));
        input.joyTriggerCalMask &= ~(1u << joyIdx);
        return false;
    }

    // Calibrate rest trigger baseline on first idle sample (handles USB & Bluetooth DS4/DualSense)
    if (!(input.joyTriggerCalMask & (1u << joyIdx))) {
        if ((ji.dwButtons & ((1u << 6) | (1u << 7))) == 0u) {
            input.joyL2Idle[joyIdx] = static_cast<U16>(ji.dwUpos & 0xFFFFu);
            input.joyR2Idle[joyIdx] = static_cast<U16>(ji.dwVpos & 0xFFFFu);
            input.joyTriggerCalMask |= (1u << joyIdx);
        }
    }

    out = {};
    const bool isSony = (input.joyIsSonyMask & (1u << joyIdx)) != 0;
    const bool isDS3 = (input.joySonyPid[joyIdx] == 0x0268u);

    out.leftX = normJoyAxis(ji.dwXpos, false);
    out.leftY = normJoyAxis(ji.dwYpos, true);
    out.rightX = normJoyAxis(ji.dwZpos, false);
    out.rightY = normJoyAxis(ji.dwRpos, true);

    if (isSony && !isDS3) {
        // DualShock 4 (0x05C4/0x09CC/0x0BA0) & DualSense PS5 (0x0CE6/0x0DF2) USB & Bluetooth HID layout
        const U16 idleL = (input.joyTriggerCalMask & (1u << joyIdx)) ? input.joyL2Idle[joyIdx] : 0u;
        const U16 idleR = (input.joyTriggerCalMask & (1u << joyIdx)) ? input.joyR2Idle[joyIdx] : 0u;
        out.leftTrigger = evalCalibratedTrigger(ji.dwUpos, idleL, (ji.dwButtons & (1u << 6)) != 0);
        out.rightTrigger = evalCalibratedTrigger(ji.dwVpos, idleR, (ji.dwButtons & (1u << 7)) != 0);

        if (ji.dwButtons & (1u << 1)) out.buttons |= 0x1000u; // Cross -> A
        if (ji.dwButtons & (1u << 2)) out.buttons |= 0x2000u; // Circle -> B
        if (ji.dwButtons & (1u << 0)) out.buttons |= 0x4000u; // Square -> X
        if (ji.dwButtons & (1u << 3)) out.buttons |= 0x8000u; // Triangle -> Y
        if (ji.dwButtons & (1u << 4)) out.buttons |= 0x0100u; // L1 -> LB
        if (ji.dwButtons & (1u << 5)) out.buttons |= 0x0200u; // R1 -> RB
        if (ji.dwButtons & (1u << 8)) out.buttons |= 0x0020u; // Share -> Back
        if (ji.dwButtons & (1u << 9)) out.buttons |= 0x0010u; // Options -> Start
        if (ji.dwButtons & (1u << 10)) out.buttons |= 0x0040u; // L3 -> LS
        if (ji.dwButtons & (1u << 11)) out.buttons |= 0x0080u; // R3 -> RS
    } else if (isDS3) {
        // DualShock 3 (PID 0x0268) button bit mapping
        if (ji.dwButtons & (1u << 8)) out.leftTrigger = 255u;  // L2
        if (ji.dwButtons & (1u << 9)) out.rightTrigger = 255u; // R2
        if (ji.dwButtons & (1u << 14)) out.buttons |= 0x1000u; // Cross -> A
        if (ji.dwButtons & (1u << 13)) out.buttons |= 0x2000u; // Circle -> B
        if (ji.dwButtons & (1u << 15)) out.buttons |= 0x4000u; // Square -> X
        if (ji.dwButtons & (1u << 12)) out.buttons |= 0x8000u; // Triangle -> Y
        if (ji.dwButtons & (1u << 10)) out.buttons |= 0x0100u; // L1 -> LB
        if (ji.dwButtons & (1u << 11)) out.buttons |= 0x0200u; // R1 -> RB
        if (ji.dwButtons & (1u << 0)) out.buttons |= 0x0020u;  // Select -> Back
        if (ji.dwButtons & (1u << 3)) out.buttons |= 0x0010u;  // Start -> Start
        if (ji.dwButtons & (1u << 1)) out.buttons |= 0x0040u;  // L3 -> LS
        if (ji.dwButtons & (1u << 2)) out.buttons |= 0x0080u;  // R3 -> RS
        if (ji.dwButtons & (1u << 4)) out.buttons |= 0x0001u;  // D-Pad Up
        if (ji.dwButtons & (1u << 5)) out.buttons |= 0x0008u;  // D-Pad Right
        if (ji.dwButtons & (1u << 6)) out.buttons |= 0x0002u;  // D-Pad Down
        if (ji.dwButtons & (1u << 7)) out.buttons |= 0x0004u;  // D-Pad Left
    } else {
        // Generic DirectInput gamepad layout
        if (ji.dwButtons & (1u << 6)) out.leftTrigger = 255u;
        if (ji.dwButtons & (1u << 7)) out.rightTrigger = 255u;
        if (ji.dwButtons & (1u << 0)) out.buttons |= 0x1000u;
        if (ji.dwButtons & (1u << 1)) out.buttons |= 0x2000u;
        if (ji.dwButtons & (1u << 2)) out.buttons |= 0x4000u;
        if (ji.dwButtons & (1u << 3)) out.buttons |= 0x8000u;
        if (ji.dwButtons & (1u << 4)) out.buttons |= 0x0100u;
        if (ji.dwButtons & (1u << 5)) out.buttons |= 0x0200u;
        if (ji.dwButtons & (1u << 8)) out.buttons |= 0x0020u;
        if (ji.dwButtons & (1u << 9)) out.buttons |= 0x0010u;
        if (ji.dwButtons & (1u << 10)) out.buttons |= 0x0040u;
        if (ji.dwButtons & (1u << 11)) out.buttons |= 0x0080u;
    }

    if (ji.dwPOV < 36000u) {
        if (ji.dwPOV <= 4500u || ji.dwPOV >= 31500u) out.buttons |= 0x0001u;
        if (ji.dwPOV >= 4500u && ji.dwPOV <= 13500u) out.buttons |= 0x0008u;
        if (ji.dwPOV >= 13500u && ji.dwPOV <= 22500u) out.buttons |= 0x0002u;
        if (ji.dwPOV >= 22500u && ji.dwPOV <= 31500u) out.buttons |= 0x0004u;
    }
    return true;
}

// Unified slot polling: 1..4 = XInput 0..3, 6..9 = PlayStation/DirectInput 0..3.
// Poll only ports known to be connected. Device discovery is throttled separately.
bool pollUnifiedSlot(GuestInput& input, U32 slot, PadState& out) {
    if (slot >= 1u && slot <= 4u) {
        const U32 xi = slot - 1u;
        if (!(input.connectedMask & (1u << xi))) return false;
        if (input.getPadState && input.getPadState(xi, &out) == 0) return true;
        input.connectedMask &= ~(1u << xi);
        return false;
    }
    if (slot >= 6u && slot <= 9u) {
#if MENU_DATA_ADDRESS
        if (native_ps::has(slot)) {
            out=native_ps::state().frame[slot-6].pad;
            return true;
        }
#endif
        return pollDirectInputPad(input, slot - 6u, out);
    }
    return false;
}

bool padHasActivity(const PadState& p) {
    if (p.buttons != 0 || p.leftTrigger > 35 || p.rightTrigger > 35) return true;
    auto abs16 = [](short v) -> int { return v < 0 ? -static_cast<int>(v) : static_cast<int>(v); };
    return abs16(p.leftX) > 9000 || abs16(p.leftY) > 9000 ||
           abs16(p.rightX) > 9000 || abs16(p.rightY) > 9000;
}

int axisLinear(int value, int deadZone) {
    if (value < -deadZone) return (value + deadZone) * 127 / (32768 - deadZone);
    if (value > deadZone) return (value - deadZone) * 127 / (32767 - deadZone);
    return 0;
}

float lookCurve(int raw, int deadZone) {
    float n = static_cast<float>(axisLinear(raw, deadZone)) / 127.0f;
    float absN = n < 0.0f ? -n : n;
    return n * (0.45f + 0.55f * absN * absN);
}

int down(const GuestInput& input, int key) {
    return input.getKeyState && (input.getKeyState(key) < 0);
}

int numScanDown(const GuestInput& input, U32 scanBit) {
    return (input.p2NumScanMask & (1u << scanBit)) != 0 ? 1 : 0;
}

void clearGuestKeys(GuestInput& input) {
    input.p2NumScanMask = 0;
    input.p2ArrowMask = 0;
    input.keyPresses = input.rightCtrlDown = 0;
}

short keyboardAxis(int positive, int negative) {
    if (positive == negative) return 0;
    return positive ? 32767 : -32768;
}

U32 angleToShort(float degrees) {
    const float scaled = degrees * (65536.0f / 360.0f);
    const int rounded = static_cast<int>(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
    return static_cast<U32>(rounded) & 0xffffu;
}

constexpr U32 keypadCycleEdge=1u<<16;
void keyboardP2(GuestInput& input, PadState& pad) {
    // Numpad minus may be pressed and released between guest commands.
    if (input.p2NumScanMask&keypadCycleEdge) {
        input.p2NumScanMask&=~keypadCycleEdge;
        input.prevButtons&=~0x8000u;
        pad.buttons|=0x8000u;
    }
    if (input.p2NumScanMask&0xc000u) {
        pad.buttons|=1u;
        input.p2NumScanMask&=~0x8000u;
    }
    // With Num Lock off, Windows assigns the same VK to a keypad key and an
    // arrow. WndProc's extended bit identifies the separate aiming keys.
    const int kRight = down(input, 0x66) || numScanDown(input, 0x4Du - 0x47u); // Numpad 6 (scan 0x4D)
    const int kLeft  = down(input, 0x64) || numScanDown(input, 0x4Bu - 0x47u); // Numpad 4 (scan 0x4B)
    const int kFwd   = down(input, 0x68) || numScanDown(input, 0x48u - 0x47u); // Numpad 8 (scan 0x48)
    const int kBack  = down(input, 0x62) || numScanDown(input, 0x50u - 0x47u); // Numpad 2 (scan 0x50)
    pad.leftX = keyboardAxis(kRight, kLeft);
    pad.leftY = keyboardAxis(kFwd, kBack);
    pad.rightX = keyboardAxis((input.p2ArrowMask & 4u) != 0, (input.p2ArrowMask & 1u) != 0);
    pad.rightY = keyboardAxis((input.p2ArrowMask & 2u) != 0, (input.p2ArrowMask & 8u) != 0);
    if (down(input, 0x60) || numScanDown(input, 0x52u - 0x47u)) pad.buttons |= 0x1000u; // Numpad 0 -> Jump (A)
    if (down(input, 0x61) || numScanDown(input, 0x4Fu - 0x47u)) pad.buttons |= 0x2000u; // Numpad 1 -> Crouch (B)
    if (down(input, 0x65) || numScanDown(input, 0x4Cu - 0x47u)) pad.buttons |= 0x4000u; // Numpad 5 -> Reload/Use (X)
    if (down(input, 0x6D) || numScanDown(input, 0x4Au - 0x47u)) pad.buttons |= 0x8000u; // Numpad - -> Switch (Y)
    if (down(input, 0x69) || numScanDown(input, 0x49u - 0x47u)) pad.buttons |= 0x0080u; // Numpad 9 -> Melee (RS)
    if (down(input, 0x67) || numScanDown(input, 0x47u - 0x47u)) pad.buttons |= 0x0040u; // Numpad 7 -> Sprint (LS)
    if (down(input, 0x63) || numScanDown(input, 0x51u - 0x47u)) pad.buttons |= 0x0200u; // Numpad 3 -> Frag (RB)
    if (down(input, 0x6A) || numScanDown(input, 13u))           pad.buttons |= 0x0100u; // Numpad * -> Tactical (LB)
    if (down(input, 0x6E) || numScanDown(input, 0x53u - 0x47u) || down(input, 0xA3)) pad.rightTrigger = 255u; // Numpad . / RCtrl -> Fire
    if (down(input, 0x6B) || numScanDown(input, 0x4Eu - 0x47u) || down(input, 0xA1)) pad.leftTrigger = 255u;  // Numpad + / RShift -> ADS
}

void resetPadGestures(U32& buttons, U32& hold, U32& target, U32& retry) {
    buttons = hold = target = retry = 0;
}

// A neutral local command still needs the guest's own selected weapon.
void selectGuestLoadout(Command& command, const U32* serverWeapons) {
    if (command.weapon || !serverWeapons) return;
    const auto* const* defs = reinterpret_cast<const U8* const*>(0x1D39E70);
    for (U32 i = 0; i < 15; ++i) {
        const U32 weapon = serverWeapons[i];
        const U8* def = defs[weapon & 255u];
        if (weapon && def && *reinterpret_cast<const U32*>(def + 0x38) == 0) {
            command.weapon = weapon;
            return;
        }
    }
}

// The host command has already been packed. Changing only that copy leaves
// cg.weaponSelect and the next CL_CreateCmd on the previous slot. Run the
// original binding 66 path directly (the physical mouse may belong to J2).
void cycleHost(Command& command) {
    const auto& selected=*reinterpret_cast<const volatile U32*>(0x9945bc);
    const auto& alternate=*reinterpret_cast<const volatile U32*>(0x9945c0);
    const U32 old=selected, oldAlt=alternate;
    reinterpret_cast<void(*)(U32,U32)>(0x4a5f70)(0,1);
    const U32 next=selected, alt=alternate;
    if (next==old && alt==oldAlt) return; // no valid switch, or scripted lock
    // Publish through the same setter as 44CA7E, including the alternate
    // mode that 57DE7E packs into the buttons mask.
    reinterpret_cast<void(*)(U32,U32,U32,U32)>(0x475f50)(0,next,command.offhand,alt);
    command.weapon=next;
    command.buttons=(command.buttons&~0x400000u) | (alt ? 0x400000u : 0u);
}

void applyPadToCommand(Command* command, float* viewAngles, const float* deltaAngles,
                       const PadState& pad, U32 elapsed, const U32* serverWeapons,
                       U32& prevButtons, U32& stance, U32& stanceHoldMs,
                       U32& targetWeapon, U32& switchHoldMs, bool mergeWithExisting, U32 wheel=0,
                       float sensitivity=1.f) {
    const signed char fwd = static_cast<signed char>(axisLinear(pad.leftY, 7849));
    const signed char rgt = static_cast<signed char>(axisLinear(pad.leftX, 7849));
    if (!mergeWithExisting || fwd != 0) command->forward = fwd;
    if (!mergeWithExisting || rgt != 0) command->right = rgt;

    const bool aiming = pad.leftTrigger > 30;
    if (pad.rightTrigger > 30) command->buttons |= 0x00000001u;
    if (aiming) command->buttons |= 0x01000800u;
    if (pad.buttons & 0x1000u) command->buttons |= 0x00000400u;
    if (pad.buttons & 0x4000u) command->buttons |= 0x00000020u; // Native +usereload.
    if (pad.buttons & 0x0080u) command->buttons |= 0x00000004u;
    // +breath_sprint (binding 9) drives two native keys. Bit 13 alone is
    // hold-breath. The movement path at 57D5F9 reads bit 1 for sprint.
    if (pad.buttons & 0x0040u) command->buttons |= 0x00002002u;
    if (pad.buttons & 0x0200u) command->buttons |= 0x00004000u;
    if (pad.buttons & 0x0100u) command->buttons |= 0x00008000u;

    const U32 clampedElapsed = elapsed < 100u ? elapsed : 100u;
    const U32 prev = prevButtons;
#if MENU_DATA_ADDRESS && INPUT_CONTEXT
    if (((pad.buttons^prev)&0x2eu) && !*reinterpret_cast<const U8*>(0xa98aac) &&
        local_menu::playing(!mergeWithExisting)) {
        constexpr U32 slots[]={0x20,2,4,8}; // Back, down, left, right
        for (U32 i=0;i<4;++i) if ((pad.buttons^prev)&slots[i])
            local_menu::action(mergeWithExisting ? 0 : 1,i,(pad.buttons&slots[i])!=0);
    }
#endif
    // "skip" is a script notification (binding 80), not a usercmd bit.
    // Deliver it once to the same local client that pressed D-pad Up.
    if ((pad.buttons & ~prev & 1u) && (*reinterpret_cast<const U32*>(0x9310f0)==2 || mergeWithExisting) &&
        !*reinterpret_cast<const U8*>(0xa98aac) && local_menu::playing(!mergeWithExisting))
        reinterpret_cast<void(*)(U32,U32)>(0x4af140)(mergeWithExisting ? 0u : 1u,80);
    const bool bHeld = (pad.buttons & 0x2000u) != 0;
    const bool bWasHeld = (prev & 0x2000u) != 0;
    if (bHeld) {
        stanceHoldMs = bWasHeld ? stanceHoldMs + clampedElapsed : 0u;
        if (stanceHoldMs >= 350u) stance = 2u;
    } else if (bWasHeld) {
        if (stanceHoldMs < 350u) stance = (stance == 0u) ? 1u : 0u;
        stanceHoldMs = 0u;
    }
    if ((pad.buttons & 0x1000u) != 0 || ((pad.buttons & 0x0040u) != 0 && fwd > 0)) {
        stance = 0u;
    }
    if (stance == 1u) command->buttons |= 0x00000200u;
    else if (stance == 2u) command->buttons |= 0x00000100u;

    const bool yPressed = (pad.buttons & 0x8000u) != 0 && (prev & 0x8000u) == 0;
    // The downed-player script listens for the native weapnext notification
    // even when there is no second inventory slot. A routed mouse-wheel
    // command has already passed through split_notify_key.
    if (yPressed && (*reinterpret_cast<const U32*>(0x9310f0)==2 || mergeWithExisting) &&
            !*reinterpret_cast<const U8*>(0xa98aac) && local_menu::playing(!mergeWithExisting)) {
        reinterpret_cast<void(*)(U32,U32)>(0x4af140)(mergeWithExisting ? 0u : 1u,66);
        if (mergeWithExisting) cycleHost(*command);
    }
    const U32 equipped=(!mergeWithExisting && serverWeapons) ? serverWeapons[(0x330-0x234)/4] : 0;
    if (!mergeWithExisting && switchHoldMs && targetWeapon) {
        bool owned=false;
        for (U32 i=0;serverWeapons && i<15;++i)
            if (serverWeapons[i]==targetWeapon) { owned=true; break; }
        if (!owned || equipped==targetWeapon) {
            switchHoldMs=targetWeapon=0;
        }
    }
    if (!mergeWithExisting && (yPressed || wheel) && serverWeapons) {
        // A second press before acknowledgement is relative to the pending
        // slot. Mouse scrolls are individual events, never a held pad button.
        const U32 current=switchHoldMs ? targetWeapon : equipped;
        U32 primaries[15];
        U32 count = 0;
        const auto* const* defs = reinterpret_cast<const U8* const*>(0x1D39E70);
        for (U32 i = 0; i < 15u; ++i) {
            const U32 weapon = serverWeapons[i];
            if (!weapon) continue;
            const U8* def = defs[weapon & 0xFFu];
            if (def && *reinterpret_cast<const U32*>(def + 0x38) == 0u) {
                primaries[count++] = weapon;
            }
        }
        if (count >= 2u) {
            U32 next = primaries[wheel==2 ? count-1 : 0];
            for (U32 i = 0; i < count; ++i) {
                if (primaries[i] == current) {
                    next = primaries[(i + (wheel==2 ? count-1 : 1)) % count];
                    break;
                }
            }
            targetWeapon = next;
            // The guest's command is rebuilt from the committed selection
            // every frame. Keep requesting the new slot across drop/raise.
            switchHoldMs = 2000u;
        }
    }
    if (!mergeWithExisting && switchHoldMs && targetWeapon) {
        // Preserve the temporary item returned by 4D4A70 until it is released.
        if (!(serverWeapons[(0x334-0x234)/4]&2u)) command->weapon = targetWeapon;
        switchHoldMs = switchHoldMs > clampedElapsed ? switchHoldMs - clampedElapsed : 0u;
        if (!switchHoldMs) targetWeapon=0;
    }
    prevButtons = pad.buttons;

    const float dt = static_cast<float>(elapsed < 50u ? elapsed : 50u) * 0.001f;
    const float adsMul = (aiming ? 0.55f : 1.0f)*sensitivity;
    const float turn = lookCurve(pad.rightX, 7800);
    const float tilt = lookCurve(pad.rightY, 7800);
    if (turn != 0.0f) {
        viewAngles[1] -= turn * 175.0f * adsMul * dt;
        if (viewAngles[1] > 180.0f) viewAngles[1] -= 360.0f;
        if (viewAngles[1] < -180.0f) viewAngles[1] += 360.0f;
        command->yaw = angleToShort(viewAngles[1]);
    }
    if (tilt != 0.0f) {
        float pitch = viewAngles[0] + deltaAngles[0];
        if (pitch > 180.0f) pitch -= 360.0f;
        if (pitch < -180.0f) pitch += 360.0f;
        pitch -= tilt * 135.0f * adsMul * dt;
        if (pitch > 85.0f) pitch = 85.0f;
        if (pitch < -85.0f) pitch = -85.0f;
        viewAngles[0] = pitch - deltaAngles[0];
        command->pitch = angleToShort(viewAngles[0]);
    }
}

void pushEngineKey(U32 key) {
    const auto que = reinterpret_cast<SysQueEventFn>(0x492e90);
    const U32 t = *reinterpret_cast<const U32*>(0x1ce2308);
    que(t, 1u, key, 1u, 0u, nullptr);
    que(t, 1u, key, 0u, 0u, nullptr);
}

void driveUiNavigation(GuestInput& input, const PadState& pad, U32 elapsed, bool localGuest=false) {
    // A menu step has a single owner and axis. Prefer the D-pad, reject
    // opposing directions and keep the previous axis near a diagonal.
    const U32 d=pad.buttons&15u;
    U32 nav=0;
    if (d) {
        const U32 v=(d&3u)==3 ? 0 : d&3u;
        const U32 h=(d&12u)==12 ? 0 : d&12u;
        nav=(h && (!v || (input.p1MenuPrevNav&12u))) ? h : v;
    } else {
        const int x=pad.leftX, y=pad.leftY;
        const int ax=x<0 ? -x : x, ay=y<0 ? -y : y;
        const int bias=(input.p1MenuPrevNav&3u) ? 3500 : (input.p1MenuPrevNav&12u) ? -3500 : 0;
        if (ay>18000 && (ax<=18000 || ay+bias>=ax)) nav=y>0 ? 1 : 2;
        else if (ax>18000) nav=x<0 ? 4 : 8;
    }
    if (pad.buttons & 0x1000u) nav |= 16u;                         // A / Cross -> Enter
    if (pad.buttons & 0x2000u) nav |= 32u;                         // B / Circle -> Escape
    if (pad.buttons & 0x0010u) nav |= 64u;                         // Start / Options -> Escape

    if (input.resumeMenuNav) {
        input.p1MenuPrevNav = nav;
        input.p1MenuRepeatMs = 0;
        input.resumeMenuNav = 0;
        return;
    }
    const U32 fresh = nav & ~input.p1MenuPrevNav;
    const U32 clamped = elapsed < 100u ? elapsed : 100u;
    bool dirRepeat = false;
    if (nav & 0x0Fu) {
        if (fresh & 0x0Fu) {
            input.p1MenuRepeatMs = 0u;
        } else {
            input.p1MenuRepeatMs += clamped;
            if (input.p1MenuRepeatMs >= 210u) {
                input.p1MenuRepeatMs = 110u;
                dirRepeat = true;
            }
        }
    } else {
        input.p1MenuRepeatMs = 0u;
    }
    const U32 fire = fresh | (dirRepeat ? (nav & 0x0Fu) : 0u);
    // Dispatch only J2's menu events to the native UI handler. Queuing these
    // globally would send Enter/Escape to the host's gameplay bindings.
    const auto send = [localGuest](U32 key) {
        if (!localGuest) return pushEngineKey(key);
        const auto ui = reinterpret_cast<void(*)(U32,U32,U32)>(0x4D9850);
        ui(0,key,1);
        ui(0,key,0);
    };
    // Never advance the cursor and confirm/cancel in the same sample.
    if (fire & (32u | 64u)) send(0x1Bu);
    else if (fire & 16u) send(0x0Du);
    else if (fire & 1u) send(0x9Au);
    else if (fire & 2u) send(0x9Bu);
    else if (fire & 4u) send(0x9Cu);
    else if (fire & 8u) send(0x9Du);
    input.p1MenuPrevNav = nav;
    input.menuPrevButtons = pad.buttons;
}

void sampleP2Input(GuestInput& input, PadState& pad, U32 admittedPad, U32 time,
                   bool synthetic, bool menuPresent) {
    input.source = 0;
    if (synthetic) {
        input.source = 3;
        if (time >= 6800 && time < 7800) pad.leftX = 21500;
        if (time >= 8700 && time < 10000) {
            pad.leftY = 23500;
            pad.rightX = 23500;
        }
        if (time >= 11800 && time < 13100) pad.rightX = -29000;
        return;
    }

    if (!input.initialized) initialize(input);
    ensureFreshDevices(input);
    if (!gameHasFocus(input)) return;

    // admittedPad: 1..4 = XInput 0..3, 5 = Keyboard, 6..9 = PlayStation/DirectInput 0..3
    if (admittedPad == 5u) {
        input.padSlot = 0;
        input.fromMenu = 0;
        input.source = 2;
#if MENU_DATA_ADDRESS
        if (local_menu::guestPC()) return;
#endif
        keyboardP2(input, pad);
        return;
    }
    if ((admittedPad >= 1u && admittedPad <= 4u) || (admittedPad >= 6u && admittedPad <= 9u)) {
        input.padSlot = admittedPad;
        input.fromMenu = 1;
        if (input.p1PadSlot == admittedPad) input.p1PadSlot = 0;
    } else if (menuPresent && input.fromMenu) {
        input.padSlot = 0;
        input.fromMenu = 0;
    }
    if (input.padSlot) {
        if (pollUnifiedSlot(input, input.padSlot, pad)) {
            input.source = 1;
        } else {
            pad = {};
        }
        return;
    }
    // Auto-latch any NON-P1 Xbox or PlayStation controller pressing START / Options in direct launch
    static const U32 scanOrder[8] = {1u, 2u, 3u, 4u, 6u, 7u, 8u, 9u};
    for (U32 i = 0; i < 8u; ++i) {
        const U32 slot = scanOrder[i];
        if (slot == input.p1PadSlot) continue;
        PadState cand{};
        if (pollUnifiedSlot(input, slot, cand) && (cand.buttons & 0x0010u)) {
            input.padSlot = slot;
            input.source = 1;
            pad = cand;
            return;
        }
    }
    if (input.getKeyState) {
        input.source = 2;
        keyboardP2(input, pad);
    }
}

#if MENU_DATA_ADDRESS
// Take the values already processed by IW5's configurable PC input pipeline.
// command->time can repeat across render passes. Accumulate motion until the
// guest queue advances, and discard the sample on a restart or a UI boundary.
void routeDesktop(GuestInput& input,Command* cmd,float* angles,U32 admitted,U32 flags,bool usingPad) {
    if (!(flags&8) || admitted!=5 || !cmd || !angles) return;
    auto& pc=local_menu::desktop();
    if (usingPad) pc.host=input.p1PadSlot;
    if (!local_menu::guestPC()) return;
    const bool capture=input.cachedFocused && !local_menu::blocksInput(1,flags&2) &&
        (!feedback::read(CAMPAIGN_PLAYING) || feedback::read(CAMPAIGN_STATE+8));
    if (!capture || !pc.valid || cmd->time-pc.stamp>100) {
        pc.deltaPitch=pc.deltaYaw=0;
        pc.buttons=0;
        if (!capture || (pc.valid && cmd->time-pc.stamp>100)) pc.cycle=0;
    }
    pc.valid=capture;
    pc.stamp=cmd->time;
    if (capture) {
        pc.deltaPitch+=angles[0]-pc.pitch;
        pc.deltaYaw+=angles[1]-pc.yaw;
        pc.buttons|=cmd->buttons & ~0x400000u;
        pc.forward=cmd->forward;
        pc.right=cmd->right;
    }
    angles[0]=pc.pitch;
    angles[1]=pc.yaw;
    cmd->pitch=angleToShort(pc.pitch);
    cmd->yaw=angleToShort(pc.yaw);
    cmd->buttons&=0x400000u;
    cmd->forward=cmd->right=0;
}
void applyDesktop(Command& cmd,float* angles,const float* delta) {
    auto& pc=local_menu::desktop();
    if (!pc.valid || cmd.time-pc.stamp>100) return;
    pc.valid=0;
    cmd.buttons|=pc.buttons;
    cmd.forward=pc.forward;
    cmd.right=pc.right;
    if (!angles || !delta) return;
    float pitch=angles[0]+delta[0]+pc.deltaPitch;
    if (pitch>180) pitch-=360;
    if (pitch< -180) pitch+=360;
    angles[0]=(pitch>85 ? 85 : pitch< -85 ? -85 : pitch)-delta[0];
    angles[1]+=pc.deltaYaw;
    if (angles[1]>180) angles[1]-=360;
    if (angles[1]< -180) angles[1]+=360;
    cmd.pitch=angleToShort(angles[0]);
    cmd.yaw=angleToShort(angles[1]);
}
#endif
void handleP1Gamepad(Command* command, float* viewAngles, const float* deltaAngles,
                     GuestInput* input, U32 p2AdmittedPad, U32 elapsed,
                     U32 flags, const U32* serverWeapons) {
    if (!input) return;
    if (!input->initialized) initialize(*input);
    ensureFreshDevices(*input);
    if (!gameHasFocus(*input)) {
#if MENU_DATA_ADDRESS
        routeDesktop(*input,command,viewAngles,p2AdmittedPad,flags,false);
#endif
        input->hostCommandOwner = 0;
        return;
    }

    const bool uiOpen = local_menu::blocksInput(0, (flags & 2u) != 0);
    const bool splitActive = (flags & 8u) != 0;
    const U32 reservedP2 = ((p2AdmittedPad >= 1u && p2AdmittedPad <= 4u) ||
                            (p2AdmittedPad >= 6u && p2AdmittedPad <= 9u))
                           ? p2AdmittedPad : (splitActive && !p2AdmittedPad ? input->padSlot : 0u);
    // Admission happens before the engine switches to two clients. Keep P2
    // reserved through that transition, including the first command frame.
    if (reservedP2 && input->p1PadSlot == reservedP2) {
        input->p1PadSlot = 0u;
    }
#if MENU_DATA_ADDRESS
    const U32 preferred=local_menu::desktop().host;
    if (splitActive && p2AdmittedPad && preferred && preferred!=reservedP2 && !input->p1PadSlot)
        input->p1PadSlot=preferred;
#endif

    PadState pad{};
    bool havePad = false;
    if (input->p1PadSlot) {
        havePad = pollUnifiedSlot(*input, input->p1PadSlot, pad);
        if (!havePad) input->p1PadSlot = 0;
    }
    if (!havePad) {
        static const U32 scanOrder[8] = {1u, 2u, 3u, 4u, 6u, 7u, 8u, 9u};
        for (U32 i = 0; i < 8u; ++i) {
            const U32 slot = scanOrder[i];
            if (slot == reservedP2) continue;
            PadState cand{};
            if (pollUnifiedSlot(*input, slot, cand) && padHasActivity(cand)) {
                // In a directly launched local match, Start claims the free guest seat.
                if (splitActive && !uiOpen && !p2AdmittedPad && !reservedP2 &&
                    (cand.buttons & 0x0010u)) continue;
                input->p1PadSlot = slot;
                pad = cand;
                havePad = true;
                break;
            }
        }
    }
#if MENU_DATA_ADDRESS
    routeDesktop(*input,command,viewAngles,p2AdmittedPad,flags,havePad && padHasActivity(pad));
#endif
    if (!havePad) {
        input->hostCommandOwner = 0;
#if MENU_DATA_ADDRESS
        *reinterpret_cast<U32*>(HOST_PAD_ACTIVE)=0;
#endif
        return;
    }
#if MENU_DATA_ADDRESS
    auto& hostDevice=*reinterpret_cast<U32*>(HOST_PAD_ACTIVE);
    if (padHasActivity(pad) || local_menu::guestPC() ||
        (splitActive && reservedP2 && preferred==input->p1PadSlot && !input->hostCommandOwner))
        hostDevice=input->p1PadSlot;
    else if (!uiOpen && command && ((command->buttons & ~0x400000u) || command->forward ||
             command->right || (viewAngles && (viewAngles[0]!=local_menu::desktop().pitch ||
                                                viewAngles[1]!=local_menu::desktop().yaw))))
        hostDevice=0;
#endif
    if (input->hostCommandOwner != input->p1PadSlot) {
        resetPadGestures(input->p1PrevButtons, input->p1StanceHoldMs,
                         input->p1TargetWeapon, input->p1SwitchHoldMs);
        input->p1Stance = 0;
        input->hostCommandOwner = input->p1PadSlot;
    }

    if (uiOpen) {
        resetPadGestures(input->p1PrevButtons, input->p1StanceHoldMs,
                         input->p1TargetWeapon, input->p1SwitchHoldMs);
        if (!input->menuInputSeat && !input->guestPauseSlot && nowTicks(*input) - input->menuLastPollTick >= 100u) {
            driveUiNavigation(*input, pad, elapsed);
        }
        // Only Start needs to stay latched while the native menu is open.
        input->p1PrevButtons = pad.buttons & 0x0010u;
        return;
    }

    if ((pad.buttons & 0x0010u) && !(input->p1PrevButtons & 0x0010u)) {
        pushEngineKey(0x1Bu); // Pause via Start / Options
    }

    if (command && viewAngles && deltaAngles) {
        float sensitivity=1.f;
#if MENU_DATA_ADDRESS
        sensitivity=local_menu::lookScale(0);
#endif
        applyPadToCommand(command, viewAngles, deltaAngles, pad, elapsed, serverWeapons,
                          input->p1PrevButtons, input->p1Stance, input->p1StanceHoldMs,
                          input->p1TargetWeapon, input->p1SwitchHoldMs, true,0,sensitivity);
    }
}

// Polled every frame from MENU_JOIN_FRAME (runs in ALL menus from boot).
// Returns packed bitmask:
//   bits  0..7 : connectedMask (0..3 XInput, 4..7 PlayStation/DirectInput)
//   bits  8..15: confirmMask   (A/Cross or Start/Options currently down)
//   bits 16..23: backMask      (B/Circle currently down)
U32 menuGesture(const PadState& pad) {
    U32 gesture=pad.buttons;
    if (pad.leftTrigger>35 || pad.rightTrigger>35 || pad.rightX>12000 ||
        pad.rightX< -12000 || pad.rightY>12000 || pad.rightY< -12000) gesture|=0x400;
    if (pad.leftY>18000) gesture|=1;
    if (pad.leftY< -18000) gesture|=2;
    if (pad.leftX< -18000) gesture|=4;
    if (pad.leftX>18000) gesture|=8;
    return gesture;
}
U32 handleMenuGamepad(GuestInput* input, U32 p2AdmittedPad, U32 flags) {
    if (!input) return 0u;
    if ((flags & 2u) && !local_menu::owner()) clearGuestKeys(*input);
    if (!input->initialized) initialize(*input);
    const U32 now = nowTicks(*input);
    U32 elapsed = input->menuLastPollTick ? (now - input->menuLastPollTick) : 16u;
    if (!elapsed && input->menuLastPollTick) {
        // Only coalesce duplicate UI calls in this clock tick.
        return input->menuLastResult;
    }
    input->menuLastPollTick = now;
    if (elapsed > 100u) elapsed = 100u;

    ensureFreshDevices(*input);
    const bool focused = gameHasFocus(*input);
    if (!focused) input->resumeMenuNav = 1;
    const bool suppressJoinPad = (flags & 1u) != 0; // On mw3_so_join wait screen
    const bool uiActive = (flags & 2u) != 0;
    const bool splitActive = (flags & 8u) != 0;
    const bool waiting = suppressJoinPad && !p2AdmittedPad;
    const bool choosingHost = !splitActive && !suppressJoinPad && !(flags & (16u|32u|256u));
    // The device that opened registration owns J1. A previously active but
    // now idle pad is available to J2, even with several pads connected.
    if (waiting && !(flags & 1024u)) input->p1PadSlot=0;
#if MENU_DATA_ADDRESS
    if ((flags & 1024u) && local_menu::desktop().host)
        input->p1PadSlot=local_menu::desktop().host;
#endif
    const U32 reservedP2 = ((p2AdmittedPad >= 1u && p2AdmittedPad <= 4u) ||
                            (p2AdmittedPad >= 6u && p2AdmittedPad <= 9u))
                           ? p2AdmittedPad : (splitActive && !waiting && !p2AdmittedPad ? input->padSlot : 0u);
    if (reservedP2 && input->p1PadSlot==reservedP2) {
        input->p1PadSlot = 0u;
    }

    U32 connected = 0u, confirm = 0u, back = 0u, waitingActivity=0;
    if (!(flags & 32u)) {
        input->guestPauseSlot = 0; // No active local match (frontend or map exit).
        input->guestPauseVisible = 0;
    }
    const bool guestMenu = (flags & 16u) != 0 || input->guestPauseSlot != 0;
    if (input->guestPauseSlot) input->guestPauseVisible = 1;
    if (input->menuInputSeat != static_cast<U32>(guestMenu)) {
        input->menuInputSeat = guestMenu;
        input->resumeMenuNav = 1;
    }
    PadState activeGuest{};
    PadState activeP1{};
    PadState candidate{};
    U32 candidateSlot = 0;
    bool haveP1 = false;
    static const U32 scanOrder[8] = {1u, 2u, 3u, 4u, 6u, 7u, 8u, 9u};
    for (U32 i = 0; i < 8u; ++i) {
        const U32 slot = scanOrder[i];
        PadState cand{};
        const bool online=pollUnifiedSlot(*input, slot, cand);
        U32 fresh=online ? menuGesture(cand) : 0;
#if MENU_DATA_ADDRESS
        auto& previousMenu=local_menu::desktop().previousMenu[i];
        const U32 previousGesture=previousMenu;
        previousMenu=static_cast<unsigned short>(fresh);
        fresh&=~previousGesture;
#endif
        if (!online) continue;
        connected |= (1u << i);
        if (cand.buttons & 0x1010u) confirm |= (1u << i); // A/Cross or Start/Options
        if (cand.buttons & 0x2000u) back |= (1u << i);    // B/Circle
        if (!focused || !uiActive) continue;
        if (suppressJoinPad && !p2AdmittedPad && (slot!=input->p1PadSlot || !(flags&1024u)) && menuGesture(cand))
            waitingActivity|=1u<<i;
        if (slot == reservedP2) {
            activeGuest = cand;
            continue;
        }
        if (slot == input->p1PadSlot) {
            activeP1 = cand;
            haveP1 = true;
        } else if (!candidateSlot && !waiting && (choosingHost ? fresh!=0 : padHasActivity(cand))) {
            candidateSlot = slot;
            candidate = cand;
        }
    }

    if (focused && uiActive && !haveP1) input->p1PadSlot=0;
    if (candidateSlot && (!haveP1 || (choosingHost && !(flags&1024u) && !menuGesture(activeP1)))) {
        if (candidateSlot!=input->p1PadSlot) input->p1MenuPrevNav=0;
        input->p1PadSlot = candidateSlot;
        activeP1 = candidate;
        haveP1 = true;
#if MENU_DATA_ADDRESS
        if (p2AdmittedPad && p2AdmittedPad!=5 && (splitActive || suppressJoinPad || (flags&256u)))
            local_menu::desktop().host=candidateSlot;
#endif
    }
    // The guest can navigate common lobbies, but must never take over a
    // host-owned pause screen, shop or in-game command stream.
    const bool shared=(flags&256u) && !(flags&32u) && !guestMenu && !suppressJoinPad;
    const bool guestNav=shared && reservedP2 && menuGesture(activeGuest) &&
                        (!haveP1 || !menuGesture(activeP1));
    if (guestNav) {
        activeP1=activeGuest;
        haveP1=true;
    }
    // Mirror physical menu input only. Synthetic Enter/Esc events and
    // gameplay triggers must not change which prompts the frontend shows.
    const U32 navSlot=guestNav ? reservedP2 : input->p1PadSlot;
#if MENU_DATA_ADDRESS
    const U32 previous=((input->menuGesture>>16)&255u)==navSlot ? input->menuGesture : 0;
    if (!guestNav && haveP1 && (menuGesture(activeP1)&~previous))
        *reinterpret_cast<U32*>(HOST_PAD_ACTIVE)=navSlot;
#endif
    input->menuGesture=(haveP1 ? menuGesture(activeP1)|(navSlot<<16) : 0) | (waitingActivity<<24);
#if MENU_DATA_ADDRESS
    local_menu::personal().editingButtons=guestMenu && focused && uiActive ? activeGuest.buttons : 0;
    local_menu::personal().menuButtons=focused && uiActive ?
        (guestMenu ? activeGuest.buttons : haveP1 ? activeP1.buttons : 0) : 0;
#endif
    if (guestMenu && focused && uiActive) {
        input->guestStartDown = (activeGuest.buttons & 0x0010u) ? reservedP2 : 0;
        const bool localGuest = (flags & 64u) != 0;
        if (localGuest && (!reservedP2 || reservedP2 == 5u)) {
            const U32 keys=input->p2ArrowMask;
            if (keys & 2u) activeGuest.buttons |= 1;
            if (keys & 8u) activeGuest.buttons |= 2;
            if (keys & 1u) activeGuest.buttons |= 4;
            if (keys & 4u) activeGuest.buttons |= 8;
            if (input->p2NumScanMask & (1u << 5)) activeGuest.buttons |= 0x1000;
            if (input->p2NumScanMask & (1u << 11)) activeGuest.buttons |= 0x2000;
        }
        if (localGuest) {
            // In gameplay Num5 is Use and Num0 is Jump. The menu maps them
            // to Accept and Back. Consume the closing press until released.
            input->armoryHeld = reservedP2 && reservedP2 != 5u
                ? activeGuest.buttons & 0x7000u
                : ((activeGuest.buttons & 0x1000u ? 0x4000u : 0u) |
                   (activeGuest.buttons & 0x2000u ? 0x1000u : 0u));
            input->keyPresses = 0;
        }
        driveUiNavigation(*input,activeGuest,elapsed,localGuest);
#if MENU_DATA_ADDRESS
        // The guest sends direct keys in its own stack. Host keys enter the
        // normal OS event queue after that stack is unbound. Never reuse a
        // held guest button or its repeat clock for the host.
        auto* hostNav=reinterpret_cast<U32*>(SPLIT_MENU_OWNER+0x10);
        if (localGuest && local_menu::owner()==3 && haveP1) {
            const U32 prev=input->p1MenuPrevNav, repeat=input->p1MenuRepeatMs;
            const U32 buttons=input->menuPrevButtons;
            input->p1MenuPrevNav=hostNav[0];
            input->p1MenuRepeatMs=hostNav[1];
            input->resumeMenuNav=!hostNav[2];
            driveUiNavigation(*input,activeP1,elapsed,local_menu::guestPC());
            hostNav[0]=input->p1MenuPrevNav;
            hostNav[1]=input->p1MenuRepeatMs;
            hostNav[2]=1;
            input->p1MenuPrevNav=prev;
            input->p1MenuRepeatMs=repeat;
            input->menuPrevButtons=buttons;
        } else hostNav[2]=0;
#endif
    } else if (focused && uiActive && haveP1 && !suppressJoinPad) {
        if ((flags&512u) && (activeP1.buttons & ~input->menuPrevButtons & 0x8000u))
            pushEngineKey('f'); // Friends shortcut in the native frontend
        if ((flags&2048u) && (activeP1.buttons & ~input->menuPrevButtons & 0x0020u))
            pushEngineKey('g'); // Native solo summary, Share / Create / Select
        bool direct=false;
#if MENU_DATA_ADDRESS
        direct=(local_menu::owner()&1) && local_menu::guestPC();
#endif
        driveUiNavigation(*input, activeP1, elapsed,direct);
    } else if (!uiActive || (focused && !haveP1)) {
        input->p1MenuPrevNav = 0u;
        input->resumeMenuNav = 0u;
    }
    // Registration dispatches face buttons separately. Let an assigned
    // host navigate without generating a second Enter, Escape or seat claim.
    U32 registration=0;
    if ((flags&128u) && focused && uiActive && haveP1) {
        if (activeP1.buttons&0x0020u) registration|=64;  // View / Back
        if (activeP1.buttons&0x8000u) registration|=128; // Y, offline help
    }
    if (suppressJoinPad && focused && uiActive) {
        if (haveP1) {
            const U32 bit=input->p1PadSlot<=4 ? input->p1PadSlot-1 : input->p1PadSlot-2;
            // An active controller that opened registration owns the host.
            // A keyboard/mouse host can instead offer the same pad to J2.
            if (bit<8 && ((flags&1024u) || p2AdmittedPad || (connected & (connected-1)))) confirm &= ~(1u<<bit);
            if ((flags&1024u) || p2AdmittedPad) {
                PadState move=activeP1;
                move.buttons&=15u;
                if (activeP1.buttons&0xf010u) {
                    move.buttons=0;
                    move.leftX=move.leftY=0;
                }
                driveUiNavigation(*input,move,elapsed);
                if (activeP1.buttons&0x1000u) input->p1MenuPrevNav|=16u;
                if (activeP1.buttons&0x2000u) input->p1MenuPrevNav|=32u;
                if (activeP1.buttons&0x0010u) input->p1MenuPrevNav|=64u;
            }
            registration=(activeP1.buttons>>12)&15u;
            if (activeP1.buttons&0x10) registration|=1;
        }
        if (activeGuest.buttons&0x4000) registration|=16;
        if (activeGuest.buttons&0x8000) registration|=32;
    }
    const U32 packed = (connected & 0xFFu) | ((confirm & 0xFFu) << 8) |
                       ((back & 0xFFu) << 16) | (registration<<24);
    input->menuLastResult = packed;
    return packed;
}

void requestGuestPause(GuestInput& input,U32 slot) {
    if (input.guestPauseSlot && (input.guestPauseVisible ||
        nowTicks(input)-input.guestPauseRequestedAt<1000u)) return;
    input.guestPauseSlot=slot;
    input.guestPauseRequestedAt=nowTicks(input);
    pushEngineKey(0x1Bu);
}

bool shouldSwallowP2Key(U32 vk, U32 lParam, GuestInput* input, U32 admittedPad, bool isKeyDown) {
    // Only swallow dedicated P2 keys when P2 is actually using keyboard
    const bool p2UsesGamepad = (admittedPad >= 1u && admittedPad <= 4u) ||
                               (admittedPad >= 6u && admittedPad <= 9u) ||
                               (input && input->padSlot != 0u && admittedPad != 5u);
    if (p2UsesGamepad || !input) return false;
#if MENU_DATA_ADDRESS
    if (admittedPad==5 && local_menu::guestPC()) {
        if (vk==0x1b && isKeyDown && !(lParam&0x40000000u) && !local_menu::owner()) {
            input->guestPauseSlot=5;
            input->guestPauseRequestedAt=nowTicks(*input);
        }
        return false; // all keys, including arrows, belong to the PC binding table
    }
#endif
    const U32 sc = (lParam >> 16) & 0xFFu;
    const bool ext = (lParam & 0x01000000u) != 0;
    // The WndProc filter runs only during local two-player gameplay.
    // Normal Enter and all keys in the global pause UI remain native.
    if (vk==0x0d && ext && sc==0x1c && !local_menu::owner()) {
        if (isKeyDown && !(lParam&0x40000000u)) requestGuestPause(*input,5u);
        return true;
    }
    const bool keypad = !ext && ((sc >= 0x47u && sc <= 0x53u) || sc == 0x37u);
    // The shared keyboard has no native binding table for J2. Latch a
    // short keypad-divide press until the next command, like D-pad up.
    if (vk==0x6fu && ext && sc==0x35u) {
        if (!isKeyDown) input->p2NumScanMask&=~0x4000u;
        else if (!(lParam&0x40000000u) && !(local_menu::owner()&2))
            input->p2NumScanMask|=0xc000u;
        return true;
    }
    const bool arrow = ext && vk >= 0x25u && vk <= 0x28u;
    if (keypad || arrow) {
        U32& mask = arrow ? input->p2ArrowMask : input->p2NumScanMask;
        const U32 bit = arrow ? vk - 0x25u : (sc == 0x37u ? 13u : sc - 0x47u);
        if (isKeyDown && !arrow && !(local_menu::owner()&2) && !(mask & (1u << bit))) {
            if (sc == 0x53u) input->keyPresses |= 1u;
            if (sc == 0x4cu) input->keyPresses |= 0x20u;
            if (sc == 0x4au) input->p2NumScanMask |= keypadCycleEdge;
        }
        if (isKeyDown) mask |= 1u << bit;
        else mask &= ~(1u << bit);
        return true;
    }
    if (vk >= 0x25u && vk <= 0x28u) return true; // Arrows (P2 aim)
    if (vk >= 0x60u && vk <= 0x6Eu) return true; // Numpad VKs
    if ((vk == 0x11u || vk == 0xa3u) && ext) {
        if (isKeyDown && !input->rightCtrlDown) input->keyPresses |= 1u;
        input->rightCtrlDown = isKeyDown;
        return true;
    }
    if (vk == 0x10u && sc == 0x36u) return true;  // Right Shift (P2 ADS)
    return false;
}

} // namespace

// Entry point dispatcher:
//   flags bit 31 == 0                        : P2 guest command builder (legacy ABI preserved)
//   flags bit 31 == 1, bit 30 == 0, bit 29==0: P1 native Xbox/PlayStation gamepad overlay
//   flags bit 31 == 1, bit 30 == 0, bit 29==1: UI menu-wide controller poll & nav (returns packed mask)
//   flags bit 31 == 1, bit 30 == 1           : MainWndProc P2 key filter (bit 29 = isKeyDown; returns 1 to swallow)
extern "C" __attribute__((section(".entry")))
U32 build_guest_input(Command* command, float* viewAngles, const float* deltaAngles,
                      GuestInput* input, U32 admittedPad, U32 elapsed,
                      U32 flags, const U32* serverWeapons) {
    if (flags & 0x80000000u) {
        if (flags & 0x40000000u) {
            const U32 vk = reinterpret_cast<U32>(command);
            const U32 lParam = reinterpret_cast<U32>(viewAngles);
            const bool isKeyDown = (flags & 0x20000000u) != 0;
            return shouldSwallowP2Key(vk, lParam, input, admittedPad, isKeyDown) ? 1u : 0u;
        }
        if (flags & 0x20000000u) {
            if ((flags&2u) && !local_menu::owner()) feedback::stop();
            return handleMenuGamepad(input, admittedPad, flags & 0x0FFFFFFFu);
        }
#if MENU_DATA_ADDRESS
        if (input && feedback::read(CAMPAIGN_PLAYING) && !feedback::read(CAMPAIGN_STATE+8)) {
            clearGuestKeys(*input);
            resetPadGestures(input->prevButtons,input->stanceHoldMs,
                             input->targetWeapon,input->switchHoldMs);
            input->guestStartDown=0;
        }
#endif
        handleP1Gamepad(command, viewAngles, deltaAngles, input, admittedPad, elapsed, flags, serverWeapons);
#if MENU_DATA_ADDRESS
        if (input) feedback::sample(*input,0,input->hostCommandOwner,
            local_menu::blocksInput(0,flags&2u) || !input->hostCommandOwner);
#endif
        return 0u;
    }

    const bool synthetic = (flags & 1u) != 0;
    const bool uiOpen = local_menu::blocksInput(1, (flags & 2u) != 0);
    // A shop is still a live two-player match. Never release the controller
    // admitted at the lobby when either player visits a station.
    const bool menuPresent = (flags & 4u) != 0 && !local_menu::owner();

    if (!synthetic && uiOpen) {
        feedback::sample(*input,1,0,true);
        if (local_menu::owner()&2) input->keyPresses = 0;
        else clearGuestKeys(*input);
        input->source = 0;
        resetPadGestures(input->prevButtons, input->stanceHoldMs,
                         input->targetWeapon, input->switchHoldMs);
        command->buttons = 0;
        command->forward = command->right = 0;
        if (menuPresent && (admittedPad == 0u || admittedPad == 5u) && input->fromMenu) {
            input->padSlot = 0;
            input->fromMenu = 0;
        }
        return 0u;
    }

    selectGuestLoadout(*command, serverWeapons);
    PadState pad{};
    sampleP2Input(*input, pad, admittedPad, command->time, synthetic, menuPresent);
    input->armoryHeld &= pad.buttons;
    pad.buttons &= ~input->armoryHeld;
    const U32 owner = input->source == 1u ? input->padSlot :
                      input->source == 2u ? 5u : input->source == 3u ? 10u : 0u;
    feedback::sample(*input,1,owner,synthetic);
    if (input->guestPauseVisible ||
        (input->guestPauseSlot && nowTicks(*input)-input->guestPauseRequestedAt >= 1000u)) {
        input->guestPauseSlot = 0;
        input->guestPauseVisible = 0;
    }
    input->menuInputSeat = 0;
    const U32 startSlot = input->source == 1u && (pad.buttons & 0x0010u) ? owner : 0;
    // A Start press used to admit a controller belongs to the join screen.
    if (startSlot && startSlot != input->guestStartDown && owner == input->guestCommandOwner) {
        requestGuestPause(*input,owner);
    }
    input->guestStartDown = startSlot;
    if (owner != input->guestCommandOwner) {
        resetPadGestures(input->prevButtons, input->stanceHoldMs,
                         input->targetWeapon, input->switchHoldMs);
        input->stance = 0;
        input->guestCommandOwner = owner;
    }
#if MENU_DATA_ADDRESS
    if (owner==5 && local_menu::guestPC()) {
        clearGuestKeys(*input);
        pad={};
        auto& pc=local_menu::desktop();
        const U32 wheel=pc.cycle;
        pc.cycle=0;
        applyPadToCommand(command,viewAngles,deltaAngles,pad,elapsed,serverWeapons,
            input->prevButtons,input->stance,input->stanceHoldMs,input->targetWeapon,input->switchHoldMs,false,wheel);
        applyDesktop(*command,viewAngles,deltaAngles);
        return 0;
    }
#endif
    if (owner == 5u) {
        command->buttons |= input->keyPresses | input->rightCtrlDown;
        input->keyPresses = 0;
    } else clearGuestKeys(*input);
    if (!owner) {
        command->buttons = 0;
        command->forward = command->right = 0;
        return 0;
    }
    float sensitivity=1.f;
#if MENU_DATA_ADDRESS
    if (input->source==1u) sensitivity=local_menu::lookScale(1);
#endif
    applyPadToCommand(command, viewAngles, deltaAngles, pad, elapsed, serverWeapons,
                      input->prevButtons, input->stance, input->stanceHoldMs,
                      input->targetWeapon, input->switchHoldMs, false,0,sensitivity);
    return 0u;
}
