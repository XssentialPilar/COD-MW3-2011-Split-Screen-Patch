// Unified native input engine for MW3 Native Split Screen:
// - Full Xbox (XInput: 360 / One / Series X|S) + PlayStation (HID/winmm: DS3 / DS4 / DualSense PS5) + DirectInput support
// - Native Player 1 controller support (Menus, Solo, Campaign, Split Screen)
// - Completely decoupled Player 2 input (Gamepad or Keyboard without bleeding into P1)
// - Dedicated P2 keyboard filter for MainWndProc so arrows/numpad never move P1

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

struct PadState {
    U32 packet;
    U16 buttons;
    U8 leftTrigger;
    U8 rightTrigger;
    short leftX, leftY, rightX, rightY;
};
static_assert(sizeof(PadState) == 16);

// winmm.dll JOYINFOEX / JOYCAPSA structs (Windows XP -> Windows 11)
struct JoyInfoEx {
    U32 dwSize;
    U32 dwFlags;
    U32 dwXpos;
    U32 dwYpos;
    U32 dwZpos;
    U32 dwRpos;
    U32 dwUpos;
    U32 dwVpos;
    U32 dwButtons;
    U32 dwButtonNumber;
    U32 dwPOV;
    U32 dwReserved1;
    U32 dwReserved2;
};
static_assert(sizeof(JoyInfoEx) == 52);

struct JoyCapsA {
    U16 wMid;
    U16 wPid;
    char szPname[32];
    U32 wXmin, wXmax, wYmin, wYmax, wZmin, wZmax;
    U32 wNumButtons, wPeriodMin, wPeriodMax;
    U32 wRmin, wRmax, wUmin, wUmax, wVmin, wVmax;
    U32 wCaps, wMaxAxes, wNumAxes, wMaxButtons;
    char szRegKey[32];
    char szOEMVxD[260];
};
static_assert(sizeof(JoyCapsA) == 404);

using GetPadState = U32 (__attribute__((stdcall)) *)(U32, PadState*);
using GetKeyState = short (__attribute__((stdcall)) *)(int);
using GetWindowProcess = U32 (__attribute__((stdcall)) *)(void*, U32*);
using JoyGetPosExFn = U32 (__attribute__((stdcall)) *)(U32, JoyInfoEx*);
using JoyGetDevCapsAFn = U32 (__attribute__((stdcall)) *)(U32, JoyCapsA*, U32);
using SysQueEventFn = void (__cdecl *)(U32, U32, U32, U32, U32, void*);

// Shared persistent state stored at GUEST_INPUT_STATE (128 bytes reserved in .iw5in)
struct GuestInput {
    GetPadState getPadState;
    GetKeyState getKeyState;
    GetWindowProcess getWindowProcess;
    U32 initialized;
    U32 padSlot;        // 1..4 = XInput 0..3, 6..9 = DirectInput/PlayStation joy 0..3, 0 = none
    U32 source;         // 0=none, 1=gamepad, 2=keyboard, 3=synthetic
    U32 prevButtons;
    U32 stance;
    U32 stanceHoldMs;
    U32 targetWeapon;
    U32 switchHoldMs;
    U32 fromMenu;
    // Extended fields for PlayStation/winmm + P1 native controller support
    JoyGetPosExFn joyGetPosEx;
    JoyGetDevCapsAFn joyGetDevCapsA;
    U32 p1PadSlot;      // 1..4 = XInput 0..3, 6..9 = PlayStation/DInput joy 0..3, 0 = auto
    U32 p1PrevButtons;
    U32 p1Stance;
    U32 p1StanceHoldMs;
    U32 p1TargetWeapon;
    U32 p1SwitchHoldMs;
    U32 p1MenuPrevNav;
    U32 p1MenuRepeatMs;
    U32 joyIsSonyMask;  // bitmask of winmm joy 0..7 that are Sony PlayStation (VID 0x054C)
    U32 joyIsXInputMask;// bitmask of winmm joy 0..7 that are Microsoft XInput (deduped)
    U32 joyCapsScanned;
    U32 reserved[7];
};
static_assert(sizeof(GuestInput) <= 128);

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

void initialize(GuestInput& input) {
    using GetModule = Module (__attribute__((stdcall)) *)(const wchar_t*);
    using GetAddress = void* (__attribute__((stdcall)) *)(Module, const char*);
    using LoadLibraryExW = Module (__attribute__((stdcall)) *)(const wchar_t*, void*, U32);
    using LoadLibraryA = Module (__attribute__((stdcall)) *)(const char*);
    const auto getModule = importFn<GetModule>(0x7e211c);
    const auto getAddress = importFn<GetAddress>(0x7e228c);
    const auto loadA = importFn<LoadLibraryA>(0x7e2184);

    if (const auto user = getModule(L"user32.dll")) {
        input.getKeyState = reinterpret_cast<GetKeyState>(getAddress(user, "GetAsyncKeyState"));
        input.getWindowProcess = reinterpret_cast<GetWindowProcess>(
            getAddress(user, "GetWindowThreadProcessId"));
    }
    if (const auto kernel = getModule(L"kernel32.dll")) {
        const auto loadEx = reinterpret_cast<LoadLibraryExW>(getAddress(kernel, "LoadLibraryExW"));
        const wchar_t* libraries[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const auto* name : libraries) {
            Module module = loadEx ? loadEx(name, nullptr, 0x800) : nullptr;
            if (module) {
                input.getPadState = reinterpret_cast<GetPadState>(getAddress(module, "XInputGetState"));
                if (input.getPadState) break;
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

void scanJoyCaps(GuestInput& input) {
    if (!input.joyGetDevCapsA) return;
    input.joyIsSonyMask = 0;
    input.joyIsXInputMask = 0;
    for (U32 j = 0; j < 8u; ++j) {
        JoyCapsA caps{};
        if (input.joyGetDevCapsA(j, &caps, sizeof(caps)) != 0) continue;
        // Sony Interactive Entertainment VID = 0x054C (DS3 / DS4 / DualSense PS5 / DualSense Edge)
        if (caps.wMid == 0x054Cu ||
            containsIgnoreCase(caps.szPname, "wireless controller") ||
            containsIgnoreCase(caps.szPname, "dualsense") ||
            containsIgnoreCase(caps.szPname, "dualshock") ||
            containsIgnoreCase(caps.szPname, "playstation")) {
            input.joyIsSonyMask |= (1u << j);
        }
        // Microsoft XInput controllers (VID 0x045E or "Xbox" / "XINPUT") are polled via XInput directly
        if (caps.wMid == 0x045Eu ||
            containsIgnoreCase(caps.szPname, "xbox") ||
            containsIgnoreCase(caps.szPname, "xinput") ||
            containsIgnoreCase(caps.szPname, "x360")) {
            input.joyIsXInputMask |= (1u << j);
        }
    }
    input.joyCapsScanned = 1;
}

bool gameHasFocus(const GuestInput& input) {
    using GetForeground = void* (__attribute__((stdcall)) *)();
    using GetProcess = U32 (__attribute__((stdcall)) *)();
    U32 owner = 0;
    const auto window = importFn<GetForeground>(0x7e2364)();
    return window && input.getWindowProcess && input.getWindowProcess(window, &owner) &&
           owner == importFn<GetProcess>(0x7e2280)();
}

short normJoyAxis(U32 v, bool invert) {
    I32 centered = static_cast<I32>(v) - 32768;
    if (invert) centered = -centered;
    if (centered > 32767) centered = 32767;
    if (centered < -32768) centered = -32768;
    return static_cast<short>(centered);
}

// Poll a PlayStation (DS3/DS4/DualSense) or DirectInput controller via winmm joyGetPosEx
bool pollDirectInputPad(GuestInput& input, U32 joyIdx, PadState& out) {
    if (!input.joyGetPosEx || joyIdx >= 8u) return false;
    if (!input.joyCapsScanned) scanJoyCaps(input);
    // Avoid double-polling Xbox controllers that XInput already handles cleanly
    if (input.getPadState && (input.joyIsXInputMask & (1u << joyIdx))) return false;

    JoyInfoEx ji{};
    ji.dwSize = sizeof(ji);
    ji.dwFlags = 0x000000FFu; // JOY_RETURNALL
    if (input.joyGetPosEx(joyIdx, &ji) != 0) return false;

    out = {};
    const bool isSony = (input.joyIsSonyMask & (1u << joyIdx)) != 0;
    // Left stick: X = left/right, Y = up(0)/down(65535) -> invert Y to match XInput (+up)
    out.leftX = normJoyAxis(ji.dwXpos, false);
    out.leftY = normJoyAxis(ji.dwYpos, true);

    if (isSony) {
        // DualShock 4 & DualSense PS5 USB/Bluetooth HID layout on Windows:
        // Z = Right Stick X, R = Right Stick Y (inverted), U = L2 (0..65535), V = R2 (0..65535)
        out.rightX = normJoyAxis(ji.dwZpos, false);
        out.rightY = normJoyAxis(ji.dwRpos, true);
        U32 l2 = ji.dwUpos >> 8;
        U32 r2 = ji.dwVpos >> 8;
        if (ji.dwButtons & (1u << 6)) l2 = 255u; // Digital L2 fallback
        if (ji.dwButtons & (1u << 7)) r2 = 255u; // Digital R2 fallback
        out.leftTrigger = static_cast<U8>(l2 > 255u ? 255u : l2);
        out.rightTrigger = static_cast<U8>(r2 > 255u ? 255u : r2);

        // Sony HID buttons: 0=Square(X), 1=Cross(A), 2=Circle(B), 3=Triangle(Y),
        // 4=L1(LB), 5=R1(RB), 8=Share(Back), 9=Options(Start), 10=L3(LS), 11=R3(RS)
        if (ji.dwButtons & (1u << 1)) out.buttons |= 0x1000u; // Cross -> A (Jump)
        if (ji.dwButtons & (1u << 2)) out.buttons |= 0x2000u; // Circle -> B (Crouch/Prone)
        if (ji.dwButtons & (1u << 0)) out.buttons |= 0x4000u; // Square -> X (Reload/Use)
        if (ji.dwButtons & (1u << 3)) out.buttons |= 0x8000u; // Triangle -> Y (Switch Weapon)
        if (ji.dwButtons & (1u << 4)) out.buttons |= 0x0100u; // L1 -> LB (Tactical)
        if (ji.dwButtons & (1u << 5)) out.buttons |= 0x0200u; // R1 -> RB (Frag)
        if (ji.dwButtons & (1u << 8)) out.buttons |= 0x0020u; // Share -> Back
        if (ji.dwButtons & (1u << 9)) out.buttons |= 0x0010u; // Options -> Start
        if (ji.dwButtons & (1u << 10)) out.buttons |= 0x0040u; // L3 -> LS (Sprint)
        if (ji.dwButtons & (1u << 11)) out.buttons |= 0x0080u; // R3 -> RS (Melee)
    } else {
        // Generic DirectInput gamepad layout
        out.rightX = normJoyAxis(ji.dwZpos, false);
        out.rightY = normJoyAxis(ji.dwRpos, true);
        if (ji.dwButtons & (1u << 6)) out.leftTrigger = 255u;
        if (ji.dwButtons & (1u << 7)) out.rightTrigger = 255u;
        if (ji.dwButtons & (1u << 0)) out.buttons |= 0x1000u; // Btn 1 -> A
        if (ji.dwButtons & (1u << 1)) out.buttons |= 0x2000u; // Btn 2 -> B
        if (ji.dwButtons & (1u << 2)) out.buttons |= 0x4000u; // Btn 3 -> X
        if (ji.dwButtons & (1u << 3)) out.buttons |= 0x8000u; // Btn 4 -> Y
        if (ji.dwButtons & (1u << 4)) out.buttons |= 0x0100u; // LB
        if (ji.dwButtons & (1u << 5)) out.buttons |= 0x0200u; // RB
        if (ji.dwButtons & (1u << 8)) out.buttons |= 0x0020u; // Back
        if (ji.dwButtons & (1u << 9)) out.buttons |= 0x0010u; // Start
        if (ji.dwButtons & (1u << 10)) out.buttons |= 0x0040u; // LS
        if (ji.dwButtons & (1u << 11)) out.buttons |= 0x0080u; // RS
    }

    // POV hat (hundredths of a degree: 0=Up, 9000=Right, 18000=Down, 27000=Left, 65535=Centered)
    if (ji.dwPOV < 36000u) {
        if (ji.dwPOV <= 4500u || ji.dwPOV >= 31500u) out.buttons |= 0x0001u; // D-Pad Up
        if (ji.dwPOV >= 4500u && ji.dwPOV <= 13500u) out.buttons |= 0x0008u; // D-Pad Right
        if (ji.dwPOV >= 13500u && ji.dwPOV <= 22500u) out.buttons |= 0x0002u; // D-Pad Down
        if (ji.dwPOV >= 22500u && ji.dwPOV <= 31500u) out.buttons |= 0x0004u; // D-Pad Left
    }
    return true;
}

// Unified slot polling: 1..4 = XInput 0..3, 6..9 = PlayStation/DirectInput joy 0..3
bool pollUnifiedSlot(GuestInput& input, U32 slot, PadState& out) {
    if (slot >= 1u && slot <= 4u) {
        return input.getPadState && input.getPadState(slot - 1u, &out) == 0;
    }
    if (slot >= 6u && slot <= 9u) {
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

// Non-linear smooth look curve (linear + cubic blend) like console CoD
float lookCurve(int raw, int deadZone) {
    float n = static_cast<float>(axisLinear(raw, deadZone)) / 127.0f;
    float absN = n < 0.0f ? -n : n;
    return n * (0.45f + 0.55f * absN * absN);
}

int down(const GuestInput& input, int key) {
    return input.getKeyState && (input.getKeyState(key) < 0);
}

U32 angleToShort(float degrees) {
    const float scaled = degrees * (65536.0f / 360.0f);
    const int rounded = static_cast<int>(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
    return static_cast<U32>(rounded) & 0xffffu;
}

void keyboardP2(const GuestInput& input, PadState& pad) {
    // Dedicated P2 keys (swallowed from P1 by MainWndProc hook so zero cross-talk!)
    pad.leftX = static_cast<short>((down(input, 0x66) - down(input, 0x64)) * 32767);
    pad.leftY = static_cast<short>((down(input, 0x68) - down(input, 0x62)) * 32767);
    pad.rightX = static_cast<short>((down(input, 0x27) - down(input, 0x25)) * 32767);
    pad.rightY = static_cast<short>((down(input, 0x26) - down(input, 0x28)) * 32767);
    if (down(input, 0x60)) pad.buttons |= 0x1000u; // Numpad 0 -> A (Jump)
    if (down(input, 0x61)) pad.buttons |= 0x2000u; // Numpad 1 -> B (Crouch/Prone)
    if (down(input, 0x65)) pad.buttons |= 0x4000u; // Numpad 5 -> X (Reload/Use)
    if (down(input, 0x6d)) pad.buttons |= 0x8000u; // Numpad - -> Y (Switch weapon)
    if (down(input, 0x69)) pad.buttons |= 0x0080u; // Numpad 9 -> RS (Melee)
    if (down(input, 0x67)) pad.buttons |= 0x0040u; // Numpad 7 -> LS (Sprint)
    if (down(input, 0x63)) pad.buttons |= 0x0200u; // Numpad 3 -> RB (Frag)
    if (down(input, 0x6a)) pad.buttons |= 0x0100u; // Numpad * -> LB (Tactical)
    if (down(input, 0x6e) || down(input, 0xa3)) pad.rightTrigger = 255u; // Numpad . / RCtrl -> Fire
    if (down(input, 0x6b) || down(input, 0xa1)) pad.leftTrigger = 255u;  // Numpad + / RShift -> ADS
}

void applyPadToCommand(Command* command, float* viewAngles, const float* deltaAngles,
                       const PadState& pad, U32 elapsed, const U32* serverWeapons,
                       U32& prevButtons, U32& stance, U32& stanceHoldMs,
                       U32& targetWeapon, U32& switchHoldMs, bool mergeWithExisting) {
    const signed char fwd = static_cast<signed char>(axisLinear(pad.leftY, 7849));
    const signed char rgt = static_cast<signed char>(axisLinear(pad.leftX, 7849));
    if (!mergeWithExisting || fwd != 0) command->forward = fwd;
    if (!mergeWithExisting || rgt != 0) command->right = rgt;

    const bool aiming = pad.leftTrigger > 30;
    if (pad.rightTrigger > 30) command->buttons |= 0x00000001u;
    if (aiming) command->buttons |= 0x01000800u;
    if (pad.buttons & 0x1000u) command->buttons |= 0x00000400u;
    if (pad.buttons & 0x4000u) command->buttons |= 0x00000030u;
    if (pad.buttons & 0x0080u) command->buttons |= 0x00000004u;
    if (pad.buttons & 0x0040u) command->buttons |= 0x00002000u;
    if (pad.buttons & 0x0200u) command->buttons |= 0x00004000u;
    if (pad.buttons & 0x0100u) command->buttons |= 0x00008000u;

    const U32 clampedElapsed = elapsed < 100u ? elapsed : 100u;
    const U32 prev = prevButtons;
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
    if (yPressed && serverWeapons) {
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
            U32 next = primaries[0];
            for (U32 i = 0; i < count; ++i) {
                if (primaries[i] == command->weapon) {
                    next = primaries[(i + 1u) % count];
                    break;
                }
            }
            targetWeapon = next;
            switchHoldMs = 400u;
        }
    }
    if (switchHoldMs > 0u && targetWeapon != 0u) {
        if (command->weapon == targetWeapon) {
            targetWeapon = 0u;
            switchHoldMs = 0u;
        } else {
            command->weapon = targetWeapon;
            switchHoldMs = switchHoldMs > clampedElapsed ? switchHoldMs - clampedElapsed : 0u;
        }
    }
    prevButtons = pad.buttons;

    const float dt = static_cast<float>(elapsed < 50u ? elapsed : 50u) * 0.001f;
    const float adsMul = aiming ? 0.55f : 1.0f;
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
    if (!gameHasFocus(input)) return;

    // admittedPad: 1..4 = XInput 0..3, 5 = Keyboard, 6..9 = PlayStation/DirectInput joy 0..3
    if (admittedPad == 5u) {
        input.padSlot = 0;
        input.fromMenu = 0;
        if (input.getKeyState) {
            input.source = 2;
            keyboardP2(input, pad);
        }
        return;
    }
    if ((admittedPad >= 1u && admittedPad <= 4u) || (admittedPad >= 6u && admittedPad <= 9u)) {
        input.padSlot = admittedPad;
        input.fromMenu = 1;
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
    // Auto-latch any Xbox or PlayStation controller pressing START / Options in direct launch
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

void handleP1Gamepad(Command* command, float* viewAngles, const float* deltaAngles,
                     GuestInput* input, U32 p2AdmittedPad, U32 elapsed,
                     U32 flags, const U32* serverWeapons) {
    if (!input) return;
    if (!input->initialized) initialize(*input);
    if (!gameHasFocus(*input)) return;

    const bool uiOpen = (flags & 2u) != 0;
    const bool splitActive = (flags & 8u) != 0;
    const U32 reservedP2 = (p2AdmittedPad >= 1u && p2AdmittedPad <= 4u) ||
                           (p2AdmittedPad >= 6u && p2AdmittedPad <= 9u)
                           ? p2AdmittedPad : input->padSlot;

    // Select a controller for P1 that is NEVER the controller assigned to P2
    PadState pad{};
    bool havePad = false;
    if (input->p1PadSlot && input->p1PadSlot != reservedP2) {
        havePad = pollUnifiedSlot(*input, input->p1PadSlot, pad);
        if (!havePad) input->p1PadSlot = 0;
    }
    if (!havePad) {
        static const U32 scanOrder[8] = {1u, 2u, 3u, 4u, 6u, 7u, 8u, 9u};
        for (U32 i = 0; i < 8u; ++i) {
            const U32 slot = scanOrder[i];
            if (splitActive && slot == reservedP2) continue;
            PadState cand{};
            if (pollUnifiedSlot(*input, slot, cand) && padHasActivity(cand)) {
                input->p1PadSlot = slot;
                pad = cand;
                havePad = true;
                break;
            }
        }
    }
    if (!havePad) return;

    if (uiOpen) {
        // Native Xbox/PlayStation UI menu navigation (Up/Down/Left/Right/Enter/Escape)
        U32 nav = 0;
        if ((pad.buttons & 0x0001u) || pad.leftY > 18000) nav |= 1u;   // Up
        if ((pad.buttons & 0x0002u) || pad.leftY < -18000) nav |= 2u;  // Down
        if ((pad.buttons & 0x0004u) || pad.leftX < -18000) nav |= 4u;  // Left
        if ((pad.buttons & 0x0008u) || pad.leftX > 18000) nav |= 8u;   // Right
        if (pad.buttons & 0x1000u) nav |= 16u;                         // A / Cross -> Enter
        if (pad.buttons & 0x2000u) nav |= 32u;                         // B / Circle -> Escape
        if (pad.buttons & 0x0010u) nav |= 64u;                         // Start / Options -> Escape

        const U32 fresh = nav & ~input->p1MenuPrevNav;
        const U32 clamped = elapsed < 100u ? elapsed : 100u;
        bool dirRepeat = false;
        if (nav & 0x0Fu) {
            if (fresh & 0x0Fu) {
                input->p1MenuRepeatMs = 0u;
            } else {
                input->p1MenuRepeatMs += clamped;
                if (input->p1MenuRepeatMs >= 210u) {
                    input->p1MenuRepeatMs = 110u;
                    dirRepeat = true;
                }
            }
        } else {
            input->p1MenuRepeatMs = 0u;
        }
        const U32 fire = fresh | (dirRepeat ? (nav & 0x0Fu) : 0u);
        if (fire & 1u) pushEngineKey(0x9Au);       // K_UPARROW
        if (fire & 2u) pushEngineKey(0x9Bu);       // K_DOWNARROW
        if (fire & 4u) pushEngineKey(0x9Cu);       // K_LEFTARROW
        if (fire & 8u) pushEngineKey(0x9Du);       // K_RIGHTARROW
        if (fire & 16u) pushEngineKey(0x0Du);      // K_ENTER
        if (fire & (32u | 64u)) pushEngineKey(0x1Bu); // K_ESCAPE
        input->p1MenuPrevNav = nav;
        input->p1PrevButtons = pad.buttons;
        return;
    }

    // Pause trigger on Start / Options button edge during live gameplay
    if ((pad.buttons & 0x0010u) && !(input->p1PrevButtons & 0x0010u)) {
        pushEngineKey(0x1Bu);
    }

    if (command && viewAngles && deltaAngles) {
        applyPadToCommand(command, viewAngles, deltaAngles, pad, elapsed, serverWeapons,
                          input->p1PrevButtons, input->p1Stance, input->p1StanceHoldMs,
                          input->p1TargetWeapon, input->p1SwitchHoldMs, true);
    }
}

bool shouldSwallowP2Key(U32 vk, U32 lParam, const GuestInput* input, U32 admittedPad) {
    // Only swallow dedicated P2 keys when P2 is actually using keyboard
    const bool p2UsesGamepad = (admittedPad >= 1u && admittedPad <= 4u) ||
                               (admittedPad >= 6u && admittedPad <= 9u) ||
                               (input && input->padSlot != 0u && admittedPad != 5u);
    if (p2UsesGamepad) return false;

    // Arrow keys (aim for P2) and Numpad keys (movement & actions for P2)
    if (vk >= 0x25u && vk <= 0x28u) return true; // VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN
    if (vk >= 0x60u && vk <= 0x6Bu) return true; // VK_NUMPAD0..9, VK_MULTIPLY, VK_ADD
    if (vk == 0x6Du || vk == 0x6Eu) return true; // VK_SUBTRACT, VK_DECIMAL
    // Right Ctrl (extended VK_CONTROL) and Right Shift (scancode 0x36) -> never block Left Ctrl/Shift!
    if (vk == 0x11u && (lParam & 0x01000000u)) return true;
    if (vk == 0x10u && (((lParam >> 16) & 0xFFu) == 0x36u)) return true;
    return false;
}

} // namespace

// Entry point dispatcher:
//   flags bit 31 == 0: P2 guest command builder (legacy ABI preserved!)
//   flags bit 31 == 1, bit 30 == 0: P1 native Xbox/PlayStation gamepad overlay & menu nav
//   flags bit 31 == 1, bit 30 == 1: MainWndProc P2 keyboard filter (returns 1 in EAX to swallow key)
extern "C" __attribute__((section(".entry")))
U32 build_guest_input(Command* command, float* viewAngles, const float* deltaAngles,
                      GuestInput* input, U32 admittedPad, U32 elapsed,
                      U32 flags, const U32* serverWeapons) {
    if (flags & 0x80000000u) {
        if (flags & 0x40000000u) {
            const U32 vk = reinterpret_cast<U32>(command);
            const U32 lParam = reinterpret_cast<U32>(viewAngles);
            return shouldSwallowP2Key(vk, lParam, input, admittedPad) ? 1u : 0u;
        }
        handleP1Gamepad(command, viewAngles, deltaAngles, input, admittedPad, elapsed, flags, serverWeapons);
        return 0u;
    }

    const bool synthetic = (flags & 1u) != 0;
    const bool uiOpen = (flags & 2u) != 0;
    const bool menuPresent = (flags & 4u) != 0;

    if (!synthetic && uiOpen) {
        input->source = 0;
        input->prevButtons = 0;
        input->stanceHoldMs = 0;
        if (menuPresent && (admittedPad == 0u || admittedPad == 5u) && input->fromMenu) {
            input->padSlot = 0;
            input->fromMenu = 0;
        }
        return 0u;
    }

    PadState pad{};
    sampleP2Input(*input, pad, admittedPad, command->time, synthetic, menuPresent);
    applyPadToCommand(command, viewAngles, deltaAngles, pad, elapsed, serverWeapons,
                      input->prevButtons, input->stance, input->stanceHoldMs,
                      input->targetWeapon, input->switchHoldMs, false);
    return 0u;
}
