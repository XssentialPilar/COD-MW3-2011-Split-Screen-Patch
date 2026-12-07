#include <windows.h>
#include <d3d9.h>
#include <xinput.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string_view>

#include "iw5_local_commands.hpp"

using Microsoft::WRL::ComPtr;

struct LocalInput {
    std::uint32_t previousTime = 0;
    std::uint32_t frameTime = 0;
    DWORD packet = 0;
    XINPUT_GAMEPAD controls{};
    bool connected = false;

    void update(std::uint32_t time, const XINPUT_STATE* state) {
        frameTime = connected && state ? std::min(time - previousTime, 200u) : 0;
        previousTime = time;
        connected = state != nullptr;
        packet = state ? state->dwPacketNumber : 0;
        controls = state ? state->Gamepad : XINPUT_GAMEPAD{};
    }
};

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void check(HRESULT result, const char* operation) {
    if (FAILED(result)) {
        std::fprintf(stderr, "%s: 0x%08lX\n", operation, static_cast<unsigned long>(result));
        throw std::runtime_error(operation);
    }
}

std::array<D3DVIEWPORT9, 2> makeViewports(DWORD width, DWORD height, bool sideBySide) {
    require(width >= 2 && height >= 2, "Target is too small for split screen");
    if (sideBySide) {
        const DWORD split = width / 2;
        return {{{0, 0, split, height, 0, 1}, {split, 0, width - split, height, 0, 1}}};
    }
    const DWORD split = height / 2;
    return {{{0, 0, width, split, 0, 1}, {0, split, width, height - split, 0, 1}}};
}

void checkLocalInputs() {
    std::array<LocalInput, 2> players{};
    XINPUT_STATE first{};
    first.dwPacketNumber = 18;
    first.Gamepad.wButtons = XINPUT_GAMEPAD_A;
    first.Gamepad.sThumbLX = 32767;
    XINPUT_STATE second{};
    second.dwPacketNumber = 75;
    second.Gamepad.wButtons = XINPUT_GAMEPAD_B;
    second.Gamepad.sThumbLX = -32768;

    players[0].update(1000, &first);
    players[1].update(1010, &second);
    players[0].update(1016, &first);
    players[1].update(1016, &second);
    require(players[0].frameTime == 16 && players[1].frameTime == 6, "Shared input clock");
    require(players[0].controls.wButtons == XINPUT_GAMEPAD_A && players[0].controls.sThumbLX == 32767,
            "Player one lost its controls");
    require(players[1].controls.wButtons == XINPUT_GAMEPAD_B && players[1].controls.sThumbLX == -32768,
            "Player two lost its controls");

    players[1].update(1250, nullptr);
    require(!players[1].connected && players[1].controls.wButtons == 0 &&
            players[1].controls.sThumbLX == 0 && players[0].packet == 18,
            "Disconnected controller left stale input or altered player one");
    players[0].update(1250, &first);
    players[1].update(1250, &second);
    require(players[0].frameTime == 200 && players[1].frameTime == 0, "Incorrect reconnection timing");
}

void checkLocalCommands() {
    iw5::LocalCommands commands;
    const iw5::PlayerBinding first{0, 0x1000, 1};
    const iw5::PlayerBinding second{1, 0x2000, 1};
    require(commands.bind(0, first), "Could not bind first player");
    require(!commands.bind(1, {0, 0x2000, 1}), "Duplicate entity index accepted");
    require(!commands.bind(1, {1, 0x1000, 1}), "Duplicate entity address accepted");
    require(commands.bind(1, second), "Could not bind second player");

    for (std::uint8_t n = 1; n <= 80; ++n) {
        iw5::UserCommand command{};
        command.front() = n;
        require(commands.enqueue(0, first, command), "Could not queue first player's command");
    }
    iw5::UserCommand command{};
    command.front() = 123;
    require(commands.enqueue(1, second, command), "Could not queue second player's command");
    require(commands.drain(1, [](const auto&, const auto&) { return false; }) == 0,
            "A rejected command was counted as delivered");
    require(commands.drain(1, [&](const auto& binding, const auto& pending) {
                return binding == second && pending.front() == 123;
            }) == 1, "Player two did not receive its own command after retry");

    std::uint8_t expected = 49;
    require(commands.drain(0, [&](const auto& binding, const auto& pending) {
                return binding == first && pending.front() == expected++;
            }) == 32, "Player one received crossed or out-of-order commands");
    require(commands.enqueue(1, second, command), "Could not queue another second-player command");
    commands.unbind(1);
    const iw5::PlayerBinding respawned{1, 0x2000, 2};
    require(commands.bind(1, respawned), "Could not bind the new entity generation");
    require(!commands.enqueue(1, second, command), "A previous life supplied a command");
    require(commands.drain(1, [](const auto&, const auto&) { return true; }) == 0,
            "Old commands leaked into the new life");
}

void reportControllers() {
    HMODULE library = LoadLibraryExW(L"xinput9_1_0.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    require(library != nullptr, "System XInput is unavailable");
    using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    const auto getState = reinterpret_cast<GetState>(GetProcAddress(library, "XInputGetState"));
    if (getState) {
        for (DWORD port = 0; port != XUSER_MAX_COUNT; ++port) {
            XINPUT_STATE state{};
            std::printf("XInput %lu: %s\n", static_cast<unsigned long>(port),
                        getState(port, &state) == ERROR_SUCCESS ? "connected" : "unavailable");
        }
    }
    FreeLibrary(library);
    require(getState != nullptr, "XInputGetState is unavailable");
}

struct Vertex {
    float x, y, z;
    D3DCOLOR color;
};

void checkViews(IDirect3DDevice9& device, DWORD width, DWORD height, bool sideBySide) {
    ComPtr<IDirect3DSurface9> target;
    ComPtr<IDirect3DSurface9> readback;
    check(device.CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0,
                                   FALSE, target.GetAddressOf(), nullptr), "CreateRenderTarget");
    check(device.CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM,
                                             readback.GetAddressOf(), nullptr), "Create readback");
    check(device.SetRenderTarget(0, target.Get()), "SetRenderTarget");
    check(device.Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1, 0), "Clear");

    constexpr std::array<D3DCOLOR, 2> colors{0xFF17C35A, 0xFFE64831};
    const auto viewports = makeViewports(width, height, sideBySide);
    check(device.BeginScene(), "BeginScene");
    for (std::size_t player = 0; player != viewports.size(); ++player) {
        check(device.SetViewport(&viewports[player]), "SetViewport");
        const auto color = colors[player];
        const Vertex vertices[]{{-1, -1, 0.5f, color}, {-1, 1, 0.5f, color},
                                {1, -1, 0.5f, color}, {1, 1, 0.5f, color}};
        check(device.DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(Vertex)),
              "Draw player viewport");
    }
    check(device.EndScene(), "EndScene");
    check(device.GetRenderTargetData(target.Get(), readback.Get()), "GetRenderTargetData");

    D3DLOCKED_RECT pixels{};
    check(readback->LockRect(&pixels, nullptr, D3DLOCK_READONLY), "LockRect");
    bool valid = true;
    for (DWORD y = 0; y != height && valid; ++y) {
        const auto row = reinterpret_cast<const DWORD*>(
            static_cast<const std::uint8_t*>(pixels.pBits) + y * pixels.Pitch);
        for (DWORD x = 0; x != width; ++x) {
            const auto player = sideBySide ? x >= viewports[1].X : y >= viewports[1].Y;
            if ((row[x] & 0xFFFFFF) != (colors[player] & 0xFFFFFF)) {
                std::fprintf(stderr, "Unexpected player color at %lu,%lu\n",
                             static_cast<unsigned long>(x), static_cast<unsigned long>(y));
                valid = false;
                break;
            }
        }
    }
    check(readback->UnlockRect(), "UnlockRect");
    require(valid, "Viewport has missing or cross-player pixels");
    std::printf("PASS: %lu x %lu, %s\n", static_cast<unsigned long>(width),
                static_cast<unsigned long>(height), sideBySide ? "side by side" : "top and bottom");
}

int main(int argc, char** argv) {
    try {
        static_assert(sizeof(void*) == 4);
        const auto option = argc == 2 ? std::string_view(argv[1]) : std::string_view{};
        require(argc == 1 || option == "--controllers" || option == "--commands-only",
                "Usage: MW3.SplitScreenCheck.x86.exe [--controllers | --commands-only]");
        checkLocalInputs();
        std::puts("PASS: independent input frames, button/axis state and disconnect");
        checkLocalCommands();
        std::puts("PASS: independent 0x40-byte command history, delivery, retry and respawn");
        if (option == "--commands-only") {
            return 0;
        }
        if (option == "--controllers") {
            reportControllers();
        }

        HWND window = CreateWindowExW(0, L"STATIC", L"MW3 split screen check", WS_POPUP,
                                       0, 0, 64, 64, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(window != nullptr, "Could not create a hidden test window");
        ComPtr<IDirect3D9> graphics;
        graphics.Attach(Direct3DCreate9(D3D_SDK_VERSION));
        require(graphics.Get() != nullptr, "Direct3D 9 unavailable");
        D3DPRESENT_PARAMETERS present{};
        present.Windowed = TRUE;
        present.hDeviceWindow = window;
        present.SwapEffect = D3DSWAPEFFECT_DISCARD;
        present.BackBufferFormat = D3DFMT_UNKNOWN;
        ComPtr<IDirect3DDevice9> device;
        check(graphics->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
                                     D3DCREATE_SOFTWARE_VERTEXPROCESSING, &present, device.GetAddressOf()),
              "CreateDevice");
        check(device->SetRenderState(D3DRS_LIGHTING, FALSE), "Disable lighting");
        check(device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE), "Disable culling");
        check(device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE), "SetFVF");
        checkViews(*device.Get(), 1920, 1200, false);
        checkViews(*device.Get(), 3440, 1440, true);
        checkViews(*device.Get(), 641, 481, false);
        checkViews(*device.Get(), 641, 481, true);
        device.Reset();
        graphics.Reset();
        DestroyWindow(window);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
