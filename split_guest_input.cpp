// Inputs owned by the second local player. The original client builds J1's command.
using U32 = unsigned int;
using Module = void*;

struct PadState {
    U32 packet;
    unsigned short buttons;
    unsigned char leftTrigger;
    unsigned char rightTrigger;
    short leftX, leftY, rightX, rightY;
};
static_assert(sizeof(PadState) == 16);

using GetPadState = U32 (__attribute__((stdcall)) *)(U32, PadState*);
using GetKeyState = short (__attribute__((stdcall)) *)(int);
using GetWindowProcess = U32 (__attribute__((stdcall)) *)(void*, U32*);

struct GuestInput {
    GetPadState getPadState;
    GetKeyState getKeyState;
    GetWindowProcess getWindowProcess;
    U32 initialized;
    U32 padSlot;
    U32 source;
    U32 prevButtons;
    U32 stance;
    U32 stanceHoldMs;
    U32 targetWeapon;
    U32 switchHoldMs;
    U32 fromMenu;
};
static_assert(sizeof(GuestInput) == 48);

struct Command {
    U32 time;
    U32 buttons;
    U32 pitch, yaw, roll;
    U32 weapon, offhand;
    signed char forward, right;
};
static_assert(__builtin_offsetof(Command, forward) == 0x1c);

template<class T> T import(U32 address) {
    return *reinterpret_cast<T*>(address);
}

void initialize(GuestInput& input) {
    using GetModule = Module (__attribute__((stdcall)) *)(const wchar_t*);
    using GetAddress = void* (__attribute__((stdcall)) *)(Module, const char*);
    using LoadLibrary = Module (__attribute__((stdcall)) *)(const wchar_t*, void*, U32);
    const auto getModule = import<GetModule>(0x7e211c);
    const auto getAddress = import<GetAddress>(0x7e228c);
    if (const auto user = getModule(L"user32.dll")) {
        input.getKeyState = reinterpret_cast<GetKeyState>(getAddress(user, "GetAsyncKeyState"));
        input.getWindowProcess = reinterpret_cast<GetWindowProcess>(
            getAddress(user, "GetWindowThreadProcessId"));
    }
    if (const auto kernel = getModule(L"kernel32.dll")) {
        const auto load = reinterpret_cast<LoadLibrary>(getAddress(kernel, "LoadLibraryExW"));
        if (load) {
            const wchar_t* libraries[] = {L"xinput1_4.dll", L"xinput9_1_0.dll"};
            for (const auto* name : libraries) {
                if (const auto module = load(name, nullptr, 0x800)) {
                    input.getPadState = reinterpret_cast<GetPadState>(
                        getAddress(module, "XInputGetState"));
                    if (input.getPadState) break;
                }
            }
        }
    }
    input.initialized = 1;
}

bool gameHasFocus(const GuestInput& input) {
    using GetForeground = void* (__attribute__((stdcall)) *)();
    using GetProcess = U32 (__attribute__((stdcall)) *)();
    U32 owner = 0;
    const auto window = import<GetForeground>(0x7e2364)();
    return window && input.getWindowProcess && input.getWindowProcess(window, &owner) &&
           owner == import<GetProcess>(0x7e2280)();
}

int axis(int value, int deadZone) {
    if (value < -deadZone) return (value + deadZone) * 127 / (32768 - deadZone);
    if (value > deadZone) return (value - deadZone) * 127 / (32767 - deadZone);
    return 0;
}

int down(const GuestInput& input, int key) {
    return input.getKeyState(key) < 0;
}

U32 angleToShort(float degrees) {
    const float scaled = degrees * (65536.0f / 360.0f);
    const int rounded = static_cast<int>(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
    return static_cast<U32>(rounded) & 0xffffu;
}

void keyboard(const GuestInput& input, PadState& pad) {
    // Numpad for movement/actions, arrows for aim. The stock keyboard setup
    // uses WASD and the mouse and has no bindings for these keys.
    pad.leftX = (down(input, 0x66) - down(input, 0x64)) * 32767;
    pad.leftY = (down(input, 0x68) - down(input, 0x62)) * 32767;
    pad.rightX = (down(input, 0x27) - down(input, 0x25)) * 32767;
    pad.rightY = (down(input, 0x26) - down(input, 0x28)) * 32767;
    if (down(input, 0x60)) pad.buttons |= 0x1000; // Numpad 0 -> A (Jump)
    if (down(input, 0x61)) pad.buttons |= 0x2000; // Numpad 1 -> B (Crouch/Prone)
    if (down(input, 0x65)) pad.buttons |= 0x4000; // Numpad 5 -> X (Reload/Use)
    if (down(input, 0x6d)) pad.buttons |= 0x8000; // Numpad - -> Y (Switch weapon)
    if (down(input, 0x69)) pad.buttons |= 0x0080; // Numpad 9 -> RS (Melee)
    if (down(input, 0x67)) pad.buttons |= 0x0040; // Numpad 7 -> LS (Sprint)
    if (down(input, 0x63)) pad.buttons |= 0x0200; // Numpad 3 -> RB (Frag)
    if (down(input, 0x6a)) pad.buttons |= 0x0100; // Numpad * -> LB (Tactical)
    if (down(input, 0x6e) || down(input, 0xa3)) pad.rightTrigger = 255; // Numpad . / RCtrl -> Fire
    if (down(input, 0x6b) || down(input, 0xa1)) pad.leftTrigger = 255;  // Numpad + / RShift -> ADS
}

void sampleInput(GuestInput& input, PadState& pad, U32 admittedPad, U32 time,
                 bool synthetic, bool menuPresent) {
    input.source = 0;
    if (synthetic) {
        input.source = 3;
        if (time >= 6800 && time < 7800) pad.leftX = 21500;
        if (time >= 8700 && time < 10000) {
            pad.leftY = 23500;
            pad.rightX = 23500;
        }
        // Turn away from the wall after the simultaneous movement test.
        if (time >= 11800 && time < 13100) pad.rightX = -29000;
        return;
    }

    if (!input.initialized) initialize(input);
    if (!gameHasFocus(input)) return;

    // The lobby supplies 1..4 for XInput or 5 for keyboard J2. A direct test
    // launch may latch one device by pressing Start. Clear menu-assigned slots when leaving lobby.
    if (admittedPad == 5u) {
        input.padSlot = 0;
        input.fromMenu = 0;
        if (input.getKeyState) {
            input.source = 2;
            keyboard(input, pad);
        }
        return;
    }
    if (admittedPad >= 1 && admittedPad <= 4) {
        input.padSlot = admittedPad;
        input.fromMenu = 1;
    } else if (menuPresent && input.fromMenu) {
        input.padSlot = 0;
        input.fromMenu = 0;
    }
    if (input.padSlot) {
        if (input.getPadState && input.getPadState(input.padSlot - 1, &pad) == 0) {
            input.source = 1;
        } else {
            pad = {};
        }
        return;
    }
    for (U32 port = 0; input.getPadState && port < 4; ++port) {
        PadState candidate{};
        if (input.getPadState(port, &candidate) == 0 && (candidate.buttons & 0x0010)) {
            input.padSlot = port + 1;
            input.source = 1;
            pad = candidate;
            return;
        }
    }
    if (input.getKeyState) {
        input.source = 2;
        keyboard(input, pad);
    }
}

extern "C" __attribute__((section(".entry")))
void build_guest_input(Command* command, float* viewAngles, const float* deltaAngles,
                       GuestInput* input, U32 admittedPad, U32 elapsed,
                       U32 flags, const U32* serverWeapons) {
    const bool synthetic = (flags & 1u) != 0;
    const bool uiOpen = (flags & 2u) != 0;
    const bool menuPresent = (flags & 4u) != 0;

    if (!synthetic && uiOpen) {
        input->source = 0;
        input->prevButtons = 0;
        input->stanceHoldMs = 0;
        if (menuPresent && (admittedPad == 0 || admittedPad == 5u) && input->fromMenu) {
            input->padSlot = 0;
            input->fromMenu = 0;
        }
        return;
    }

    PadState pad{};
    sampleInput(*input, pad, admittedPad, command->time, synthetic, menuPresent);
    command->forward = static_cast<signed char>(axis(pad.leftY, 7849));
    command->right = static_cast<signed char>(axis(pad.leftX, 7849));

    if (pad.rightTrigger > 30) command->buttons |= 0x00000001u;
    if (pad.leftTrigger > 30) command->buttons |= 0x01000800u;
    if (pad.buttons & 0x1000u) command->buttons |= 0x00000400u;
    if (pad.buttons & 0x4000u) command->buttons |= 0x00000030u;
    if (pad.buttons & 0x0080u) command->buttons |= 0x00000004u;
    if (pad.buttons & 0x0040u) command->buttons |= 0x00002000u;
    if (pad.buttons & 0x0200u) command->buttons |= 0x00004000u;
    if (pad.buttons & 0x0100u) command->buttons |= 0x00008000u;

    const U32 clampedElapsed = elapsed < 100u ? elapsed : 100u;
    const U32 prev = input->prevButtons;
    const bool bHeld = (pad.buttons & 0x2000u) != 0;
    const bool bWasHeld = (prev & 0x2000u) != 0;
    if (bHeld) {
        input->stanceHoldMs = bWasHeld ? input->stanceHoldMs + clampedElapsed : 0u;
        if (input->stanceHoldMs >= 350u) input->stance = 2u;
    } else if (bWasHeld) {
        if (input->stanceHoldMs < 350u) input->stance = (input->stance == 0u) ? 1u : 0u;
        input->stanceHoldMs = 0u;
    }
    if ((pad.buttons & 0x1000u) != 0 || ((pad.buttons & 0x0040u) != 0 && command->forward > 0)) {
        input->stance = 0u;
    }
    if (input->stance == 1u) command->buttons |= 0x00000200u;
    else if (input->stance == 2u) command->buttons |= 0x00000100u;

    const bool yPressed = (pad.buttons & 0x8000u) != 0 && (prev & 0x8000u) == 0;
    if (yPressed && serverWeapons) {
        U32 primaries[15];
        U32 count = 0;
        const auto* const* defs = reinterpret_cast<const unsigned char* const*>(0x1D39E70);
        for (U32 i = 0; i < 15u; ++i) {
            const U32 weapon = serverWeapons[i];
            if (!weapon) continue;
            const unsigned char* def = defs[weapon & 0xFFu];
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
            input->targetWeapon = next;
            input->switchHoldMs = 400u;
        }
    }
    if (input->switchHoldMs > 0u && input->targetWeapon != 0u) {
        if (command->weapon == input->targetWeapon) {
            input->targetWeapon = 0u;
            input->switchHoldMs = 0u;
        } else {
            command->weapon = input->targetWeapon;
            input->switchHoldMs = input->switchHoldMs > clampedElapsed ? input->switchHoldMs - clampedElapsed : 0u;
        }
    }
    input->prevButtons = pad.buttons;

    const float dt = static_cast<float>(elapsed < 50u ? elapsed : 50u) * 0.001f;
    const int turn = axis(pad.rightX, 8689);
    const int tilt = axis(pad.rightY, 8689);
    if (turn) {
        viewAngles[1] -= static_cast<float>(turn) * (140.0f / 127.0f) * dt;
        if (viewAngles[1] > 180.0f) viewAngles[1] -= 360.0f;
        if (viewAngles[1] < -180.0f) viewAngles[1] += 360.0f;
        command->yaw = angleToShort(viewAngles[1]);
    }
    if (tilt) {
        float pitch = viewAngles[0] + deltaAngles[0];
        if (pitch > 180.0f) pitch -= 360.0f;
        if (pitch < -180.0f) pitch += 360.0f;
        pitch -= static_cast<float>(tilt) * (115.0f / 127.0f) * dt;
        if (pitch > 85.0f) pitch = 85.0f;
        if (pitch < -85.0f) pitch = -85.0f;
        viewAngles[0] = pitch - deltaAngles[0];
        command->pitch = angleToShort(viewAngles[0]);
    }
}

