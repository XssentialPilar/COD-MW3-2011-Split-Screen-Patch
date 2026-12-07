// Locate writes to two overwritten settings pointers in the isolated x86 test.
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <map>
#include <string>

namespace {
constexpr DWORD font_pointer = 0x968410;
constexpr DWORD fov_pointer = 0x968418;
constexpr DWORD local_client_count = 0x9310F0;
constexpr DWORD wow_breakpoint = 0x4000001F;
constexpr DWORD wow_single_step = 0x4000001E;

bool arm_write_breakpoints(HANDLE thread) {
    WOW64_CONTEXT context{};
    context.ContextFlags = WOW64_CONTEXT_DEBUG_REGISTERS;
    if (!Wow64GetThreadContext(thread, &context)) {
        return false;
    }
    context.Dr0 = font_pointer;
    context.Dr1 = fov_pointer;
    context.Dr6 = 0;
    // Local write breakpoints of four bytes each.
    context.Dr7 = 0x00DD0005;
    return Wow64SetThreadContext(thread, &context) != 0;
}

DWORD read_dword(HANDLE process, DWORD address) {
    DWORD value = 0;
    ReadProcessMemory(process, reinterpret_cast<const void*>(static_cast<ULONG_PTR>(address)),
                      &value, sizeof(value), nullptr);
    return value;
}
}

int main() {
    const auto lab = std::filesystem::absolute(L"Primary HUD probe lab");
    const auto executable = lab / L"iw5sp.exe";
    std::wstring command = L"\"" + executable.wstring() +
        L"\" +set ui_load_so_level so_survival_mp_paris +devmap dvarstring(ui_load_so_level)";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                        0, nullptr, lab.c_str(), &startup, &process)) {
        std::fprintf(stderr, "CreateProcessW failed (%lu)\n", GetLastError());
        return 1;
    }
    std::printf("Waiting for map initialization in the isolated IW5 test (PID %lu)\n", process.dwProcessId);
    std::fflush(stdout);
    CloseHandle(process.hThread);
    const ULONGLONG load_deadline = GetTickCount64() + 120000;
    while (read_dword(process.hProcess, fov_pointer) == 0) {
        if (WaitForSingleObject(process.hProcess, 10) != WAIT_TIMEOUT ||
            GetTickCount64() >= load_deadline) {
            std::fprintf(stderr, "Map initialization did not register the watched setting\n");
            CloseHandle(process.hProcess);
            return 1;
        }
    }
    if (!DebugActiveProcess(process.dwProcessId)) {
        std::fprintf(stderr, "DebugActiveProcess failed (%lu)\n", GetLastError());
        CloseHandle(process.hProcess);
        return 1;
    }
    std::printf("Watching writes during map initialization\n");
    std::fflush(stdout);
    std::map<DWORD, HANDLE> threads;
    const ULONGLONG deadline = GetTickCount64() + 60000;
    int result = 1;
    while (GetTickCount64() < deadline) {
        DEBUG_EVENT event{};
        if (!WaitForDebugEvent(&event, 1000)) {
            if (GetLastError() == ERROR_SEM_TIMEOUT) {
                continue;
            }
            std::fprintf(stderr, "WaitForDebugEvent failed (%lu)\n", GetLastError());
            break;
        }
        DWORD status = DBG_CONTINUE;
        bool finished = false;
        switch (event.dwDebugEventCode) {
            case CREATE_PROCESS_DEBUG_EVENT:
                threads.emplace(event.dwThreadId, event.u.CreateProcessInfo.hThread);
                if (event.u.CreateProcessInfo.hFile) {
                    CloseHandle(event.u.CreateProcessInfo.hFile);
                }
                break;
            case CREATE_THREAD_DEBUG_EVENT:
                threads.emplace(event.dwThreadId, event.u.CreateThread.hThread);
                arm_write_breakpoints(event.u.CreateThread.hThread);
                break;
            case EXIT_THREAD_DEBUG_EVENT:
                threads.erase(event.dwThreadId);
                break;
            case LOAD_DLL_DEBUG_EVENT:
                if (event.u.LoadDll.hFile) {
                    CloseHandle(event.u.LoadDll.hFile);
                }
                break;
            case EXCEPTION_DEBUG_EVENT: {
                const auto& exception = event.u.Exception.ExceptionRecord;
                const auto thread = threads.find(event.dwThreadId);
                const DWORD code = exception.ExceptionCode;
                status = DBG_EXCEPTION_NOT_HANDLED;
                if (code == EXCEPTION_BREAKPOINT || code == wow_breakpoint) {
                    for (const auto& entry : threads) {
                        arm_write_breakpoints(entry.second);
                    }
                    status = DBG_CONTINUE;
                } else if ((code == EXCEPTION_SINGLE_STEP || code == wow_single_step) &&
                           thread != threads.end()) {
                    WOW64_CONTEXT context{};
                    context.ContextFlags = WOW64_CONTEXT_DEBUG_REGISTERS | WOW64_CONTEXT_CONTROL |
                                           WOW64_CONTEXT_INTEGER;
                    if (Wow64GetThreadContext(thread->second, &context) && (context.Dr6 & 3)) {
                        std::printf("WRITE tid=%lu next=%08lx dr6=%08lx font=%08lx fov=%08lx "
                                    "players=%lu eax=%08lx ecx=%08lx edi=%08lx esp=%08lx top=%08lx\n",
                                    event.dwThreadId, context.Eip, context.Dr6,
                                    read_dword(process.hProcess, font_pointer),
                                    read_dword(process.hProcess, fov_pointer),
                                    read_dword(process.hProcess, local_client_count),
                                    context.Eax, context.Ecx, context.Edi, context.Esp,
                                    read_dword(process.hProcess, context.Esp));
                        std::fflush(stdout);
                        arm_write_breakpoints(thread->second);
                        status = DBG_CONTINUE;
                    }
                } else if (code == EXCEPTION_ACCESS_VIOLATION && !event.u.Exception.dwFirstChance) {
                    std::printf("Unhandled AV at %p accessing %p\n", exception.ExceptionAddress,
                                reinterpret_cast<void*>(exception.ExceptionInformation[1]));
                    std::fflush(stdout);
                }
                break;
            }
            case EXIT_PROCESS_DEBUG_EVENT:
                std::printf("Exit %08lx\n", event.u.ExitProcess.dwExitCode);
                result = 0;
                finished = true;
                break;
            default:
                break;
        }
        if (!ContinueDebugEvent(event.dwProcessId, event.dwThreadId, status)) {
            std::fprintf(stderr, "ContinueDebugEvent failed (%lu)\n", GetLastError());
            break;
        }
        if (finished) {
            break;
        }
    }
    CloseHandle(process.hProcess);
    return result;
}
