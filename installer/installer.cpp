#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define _WIN32_IE 0x0501
#define _WIN32_WINNT 0x0501

#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <objbase.h>
#include <stdint.h>

#include "inflate.h"
#include "i18n.h"

// Provide compiler-required memcpy/memset symbols for -nostdlib builds.
extern "C" {
void* __cdecl memcpy(void* dst, const void* src, size_t n) { return mw3_memcpy(dst, src, n); }
void* __cdecl memset(void* dst, int v, size_t n) { return mw3_memset(dst, v, n); }
}

// ============================================================================
// Embedded Payload Format (RCDATA ID 101)
// ============================================================================
static const uint32_t PAYLOAD_MAGIC = 0x5033574Du; // "MW3P"
static const int RES_PAYLOAD_ID = 101;

struct PayloadHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t entry_count;
    uint32_t reserved;
};

struct PayloadEntry {
    char rel_path[64];
    uint32_t flags;       // bit 0 = core exe (iw5sp.exe), bit 1 = asset (splash/logo)
    uint32_t raw_size;
    uint32_t comp_size;
    uint32_t data_offset;
    uint8_t sha256[32];
};

// ============================================================================
// Control IDs & Custom Messages
// ============================================================================
enum {
    ID_BTN_BACK = 1001,
    ID_BTN_NEXT = 1002,
    ID_BTN_CANCEL = 1003,
    ID_COMBO_LANG = 1010,
    ID_CHK_ALPHA = 1011,
    ID_EDIT_PATH = 1020,
    ID_BTN_BROWSE = 1021,
    ID_BTN_ADMIN = 1022,
    ID_OPT_REPLACE_EXE = 1030,
    ID_OPT_ADD_ASSETS = 1031,
    ID_OPT_SC_GAME = 1032,
    ID_OPT_SC_DESKTOP = 1033,
    ID_OPT_UNINST = 1034,
    ID_PROG_BAR = 1040,
    ID_EDIT_LOG = 1041,
    ID_CHK_LAUNCH_DIRECT = 1050,
    ID_CHK_LAUNCH_MENU = 1051,

    WM_APP_PROGRESS = WM_APP + 1,
    WM_APP_LOG = WM_APP + 2,
    WM_APP_DONE = WM_APP + 3
};

// ============================================================================
// String & Path Utilities (Zero CRT)
// ============================================================================
static void wstr_copy(wchar_t* dst, size_t cap, const wchar_t* src) {
    if (!cap) return;
    size_t i = 0;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = 0;
}

static void wstr_cat(wchar_t* dst, size_t cap, const wchar_t* src) {
    size_t len = (size_t)lstrlenW(dst);
    if (len >= cap) return;
    wstr_copy(dst + len, cap - len, src);
}

static void ascii_to_wstr(wchar_t* dst, size_t cap, const char* src) {
    if (!cap) return;
    size_t i = 0;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = (wchar_t)(unsigned char)src[i];
        ++i;
    }
    dst[i] = 0;
}

static void path_join(wchar_t* out, size_t cap, const wchar_t* base, const wchar_t* child) {
    wstr_copy(out, cap, base);
    size_t len = (size_t)lstrlenW(out);
    while (len > 0 && (out[len - 1] == L'\\' || out[len - 1] == L'/')) {
        out[--len] = 0;
    }
    if (len > 0) wstr_cat(out, cap, L"\\");
    wstr_cat(out, cap, child);
}

static void path_dirname(wchar_t* out, size_t cap, const wchar_t* full) {
    wstr_copy(out, cap, full);
    int len = lstrlenW(out);
    while (len > 0 && out[len - 1] != L'\\' && out[len - 1] != L'/') --len;
    if (len > 0) out[len - 1] = 0;
}

static bool wstr_icontains(const wchar_t* haystack, const wchar_t* needle) {
    int hlen = lstrlenW(haystack);
    int nlen = lstrlenW(needle);
    if (nlen == 0) return true;
    for (int i = 0; i <= hlen - nlen; ++i) {
        bool match = true;
        for (int j = 0; j < nlen; ++j) {
            wchar_t a = haystack[i + j];
            wchar_t b = needle[j];
            if (a >= L'A' && a <= L'Z') a = (wchar_t)(a + 32);
            if (b >= L'A' && b <= L'Z') b = (wchar_t)(b + 32);
            if (a != b) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

static bool file_exists(const wchar_t* path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool dir_exists(const wchar_t* path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool can_write_dir(const wchar_t* dir) {
    if (!dir_exists(dir)) return false;
    wchar_t probe[MAX_PATH * 2];
    path_join(probe, MAX_PATH * 2, dir, L".mw3ss_write_test.tmp");
    HANDLE h = CreateFileW(probe, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    DeleteFileW(probe);
    return true;
}

static bool write_all_file(const wchar_t* path, const uint8_t* data, DWORD size) {
    SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written_total = 0;
    while (written_total < size) {
        DWORD chunk = 0;
        if (!WriteFile(h, data + written_total, size - written_total, &chunk, nullptr) || chunk == 0) {
            CloseHandle(h);
            return false;
        }
        written_total += chunk;
    }
    CloseHandle(h);
    return true;
}

// ============================================================================
// Shortcut Creation via COM IShellLinkW (XP - Windows 11)
// ============================================================================
static bool create_shortcut(const wchar_t* lnk_path, const wchar_t* target_exe,
                            const wchar_t* args, const wchar_t* work_dir, const wchar_t* desc) {
    IShellLinkW* psl = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, (void**)&psl);
    if (FAILED(hr) || !psl) return false;

    psl->SetPath(target_exe);
    if (args && args[0]) psl->SetArguments(args);
    if (work_dir && work_dir[0]) psl->SetWorkingDirectory(work_dir);
    if (desc && desc[0]) psl->SetDescription(desc);
    psl->SetIconLocation(target_exe, 0);

    IPersistFile* ppf = nullptr;
    hr = psl->QueryInterface(IID_IPersistFile, (void**)&ppf);
    bool ok = false;
    if (SUCCEEDED(hr) && ppf) {
        ok = SUCCEEDED(ppf->Save(lnk_path, TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

// ============================================================================
// MW3 Installation Auto-Detection (Steam, Retail, Repacks, All Drives)
// ============================================================================
static int check_mw3_folder(const wchar_t* dir) {
    // Returns: 0 = invalid/missing, 1 = partial, 2 = valid MW3 directory
    if (!dir || !dir[0] || !dir_exists(dir)) return 0;
    wchar_t p[MAX_PATH * 2];
    int score = 0;
    path_join(p, MAX_PATH * 2, dir, L"iw5sp.exe");
    if (file_exists(p)) score += 2;
    path_join(p, MAX_PATH * 2, dir, L"main");
    if (dir_exists(p)) score += 2;
    path_join(p, MAX_PATH * 2, dir, L"zone");
    if (dir_exists(p)) score += 2;
    path_join(p, MAX_PATH * 2, dir, L"mss32.dll");
    if (file_exists(p)) score += 1;
    path_join(p, MAX_PATH * 2, dir, L"binkw32.dll");
    if (file_exists(p)) score += 1;
    if (score >= 4) return 2;
    if (score >= 1) return 1;
    return 1; // Directory exists; allow user with warning
}

static bool read_reg_str(HKEY root, const wchar_t* subkey, const wchar_t* value, wchar_t* out, DWORD cap) {
    HKEY hkey = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hkey) != ERROR_SUCCESS) return false;
    DWORD type = 0;
    DWORD bytes = cap * sizeof(wchar_t);
    LONG rc = RegQueryValueExW(hkey, value, nullptr, &type, (LPBYTE)out, &bytes);
    RegCloseKey(hkey);
    return rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && out[0] != 0;
}

static bool autodetect_mw3_path(wchar_t* out, size_t cap) {
    // 1. Check Steam registry
    wchar_t steam_dir[MAX_PATH] = {0};
    if (read_reg_str(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", steam_dir, MAX_PATH) ||
        read_reg_str(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", steam_dir, MAX_PATH) ||
        read_reg_str(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Wow6432Node\\Valve\\Steam", L"InstallPath", steam_dir, MAX_PATH)) {
        for (int i = 0; steam_dir[i]; ++i) if (steam_dir[i] == L'/') steam_dir[i] = L'\\';
        wchar_t cand[MAX_PATH * 2];
        path_join(cand, MAX_PATH * 2, steam_dir, L"steamapps\\common\\Call of Duty Modern Warfare 3");
        if (check_mw3_folder(cand) == 2) { wstr_copy(out, cap, cand); return true; }
    }

    // 2. Check common install folders across all fixed drives C..Z
    static const wchar_t* suffixes[] = {
        L":\\Program Files (x86)\\Steam\\steamapps\\common\\Call of Duty Modern Warfare 3",
        L":\\Program Files\\Steam\\steamapps\\common\\Call of Duty Modern Warfare 3",
        L":\\SteamLibrary\\steamapps\\common\\Call of Duty Modern Warfare 3",
        L":\\Program Files (x86)\\Call of Duty - Modern Warfare 3",
        L":\\Program Files\\Call of Duty - Modern Warfare 3",
        L":\\Program Files (x86)\\Call of Duty Modern Warfare 3",
        L":\\Program Files\\Call of Duty Modern Warfare 3",
        L":\\Games\\Call of Duty - Modern Warfare 3",
        L":\\Games\\Call of Duty Modern Warfare 3",
        L":\\Games\\MW3",
        L":\\Juegos\\Call of Duty - Modern Warfare 3",
        L":\\Juegos\\MW3"
    };
    DWORD drives = GetLogicalDrives();
    for (int d = 2; d < 26; ++d) { // C: to Z:
        if (!(drives & (1u << d))) continue;
        wchar_t cand[MAX_PATH * 2];
        for (size_t s = 0; s < sizeof(suffixes) / sizeof(suffixes[0]); ++s) {
            cand[0] = (wchar_t)(L'A' + d);
            cand[1] = 0;
            wstr_cat(cand, MAX_PATH * 2, suffixes[s]);
            if (check_mw3_folder(cand) == 2) {
                wstr_copy(out, cap, cand);
                return true;
            }
        }
    }
    return false;
}

// ============================================================================
// Global Installer State
// ============================================================================
struct AppState {
    HINSTANCE hInst;
    HWND hWnd;
    HFONT hFont;
    HFONT hFontBold;
    HFONT hFontTitle;
    HBRUSH hBrushHeader;
    HBRUSH hBrushWarn;
    HBRUSH hBrushWhite;

    int lang_idx;
    int page; // 0=Welcome, 1=Folder, 2=Options, 3=Progress, 4=Finish
    bool accepted_alpha;
    bool auto_detected;
    bool install_running;
    bool install_succeeded;

    bool opt_replace_exe;
    bool opt_add_assets;
    bool opt_sc_game;
    bool opt_sc_desktop;
    bool opt_register_uninst;
    bool chk_launch_direct;
    bool chk_launch_menu;

    wchar_t target_dir[MAX_PATH * 2];

    // Persistent controls
    HWND hBtnBack, hBtnNext, hBtnCancel;
    // Page 0
    HWND hLblLang, hComboLang, hLblWelHead, hLblWelBody, hBoxAlpha, hLblAlphaBody, hChkAlpha;
    // Page 1
    HWND hLblDirHead, hLblDirDesc, hLblDir, hEditPath, hBtnBrowse, hLblDirStatus, hBtnAdmin;
    // Page 2
    HWND hLblOptHead, hLblOptDesc, hOptExe, hOptAssets, hOptScGame, hOptScDesk, hOptUninst, hLblOptNote;
    // Page 3
    HWND hLblProgHead, hLblProgDesc, hProgBar, hEditLog;
    // Page 4
    HWND hLblFinHead, hLblFinBody, hBoxCtrl, hLblCtrlBody, hChkDirect, hChkMenu;
};

static AppState g_app;

static const LangStrings& L() { return g_langs[g_app.lang_idx]; }

// ============================================================================
// Core Install & Uninstall Engine (Used by both GUI Thread and Silent Mode)
// ============================================================================
static void post_log(HWND hWnd, const wchar_t* text) {
    if (!hWnd || !text) return;
    size_t len = (size_t)lstrlenW(text) + 1;
    wchar_t* copy = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, len * sizeof(wchar_t));
    if (copy) {
        wstr_copy(copy, len, text);
        PostMessageW(hWnd, WM_APP_LOG, 0, (LPARAM)copy);
    }
}

static void post_prog(HWND hWnd, int pct) {
    if (hWnd) PostMessageW(hWnd, WM_APP_PROGRESS, (WPARAM)pct, 0);
}

static bool register_uninstaller(const wchar_t* target_dir, const wchar_t* uninst_exe) {
    HKEY hkey = nullptr;
    const wchar_t* sub = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MW3NativeSplitScreen";
    if (RegCreateKeyExW(HKEY_CURRENT_USER, sub, 0, nullptr, 0, KEY_WRITE, nullptr, &hkey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    auto set_sz = [&](const wchar_t* name, const wchar_t* val) {
        RegSetValueExW(hkey, name, 0, REG_SZ, (const BYTE*)val, (DWORD)((lstrlenW(val) + 1) * sizeof(wchar_t)));
    };
    wchar_t cmd[MAX_PATH * 3];
    wstr_copy(cmd, MAX_PATH * 3, L"\"");
    wstr_cat(cmd, MAX_PATH * 3, uninst_exe);
    wstr_cat(cmd, MAX_PATH * 3, L"\" /UNINSTALL /D=\"");
    wstr_cat(cmd, MAX_PATH * 3, target_dir);
    wstr_cat(cmd, MAX_PATH * 3, L"\"");

    set_sz(L"DisplayName", L"MW3 Native Split Screen (v0.3.0-prealpha)");
    set_sz(L"DisplayVersion", L"0.3.0-prealpha");
    set_sz(L"Publisher", L"MW3 Native Split Screen Project");
    set_sz(L"InstallLocation", target_dir);
    set_sz(L"UninstallString", cmd);
    set_sz(L"DisplayIcon", uninst_exe);
    DWORD one = 1;
    RegSetValueExW(hkey, L"NoModify", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegSetValueExW(hkey, L"NoRepair", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegCloseKey(hkey);
    return true;
}

static bool perform_install(HWND hWnd, const wchar_t* target_dir, bool replace_exe, bool replace_assets,
                            bool sc_game, bool sc_desktop, bool reg_uninst) {
    const LangStrings& tr = L();
    post_log(hWnd, tr.log_start);
    post_prog(hWnd, 5);

    if (!dir_exists(target_dir)) {
        if (!CreateDirectoryW(target_dir, nullptr)) {
            post_log(hWnd, tr.log_error);
            return false;
        }
    }

    // Load embedded payload resource
    HRSRC hRes = FindResourceW(g_app.hInst, MAKEINTRESOURCEW(RES_PAYLOAD_ID), RT_RCDATA);
    if (!hRes) { post_log(hWnd, tr.log_error); return false; }
    HGLOBAL hMem = LoadResource(g_app.hInst, hRes);
    if (!hMem) { post_log(hWnd, tr.log_error); return false; }
    DWORD res_size = SizeofResource(g_app.hInst, hRes);
    const uint8_t* blob = (const uint8_t*)LockResource(hMem);
    if (!blob || res_size < sizeof(PayloadHeader)) { post_log(hWnd, tr.log_error); return false; }

    const PayloadHeader* hdr = (const PayloadHeader*)blob;
    if (hdr->magic != PAYLOAD_MAGIC || hdr->entry_count == 0 ||
        sizeof(PayloadHeader) + hdr->entry_count * sizeof(PayloadEntry) > res_size) {
        post_log(hWnd, tr.log_error);
        return false;
    }

    // Create backup directory
    wchar_t backup_dir[MAX_PATH * 2];
    path_join(backup_dir, MAX_PATH * 2, target_dir, L"mw3_splitscreen_backup");
    CreateDirectoryW(backup_dir, nullptr);

    const PayloadEntry* entries = (const PayloadEntry*)(blob + sizeof(PayloadHeader));
    for (uint32_t i = 0; i < hdr->entry_count; ++i) {
        const PayloadEntry& e = entries[i];
        bool is_core = (e.flags & 1u) != 0;
        bool is_asset = (e.flags & 2u) != 0;

        wchar_t rel_w[128];
        ascii_to_wstr(rel_w, 128, e.rel_path);
        wchar_t dest_path[MAX_PATH * 2];
        path_join(dest_path, MAX_PATH * 2, target_dir, rel_w);

        if (is_core && !replace_exe) continue;
        if (is_asset && !replace_assets && file_exists(dest_path)) continue;

        // Back up original file once (never overwrite an existing original backup)
        wchar_t bak_path[MAX_PATH * 2];
        path_join(bak_path, MAX_PATH * 2, backup_dir, rel_w);
        if (file_exists(dest_path)) {
            if (!file_exists(bak_path)) {
                if (!CopyFileW(dest_path, bak_path, FALSE)) {
                    post_log(hWnd, tr.log_error);
                    return false;
                }
                post_log(hWnd, tr.log_backup_ok);
            } else {
                post_log(hWnd, tr.log_backup_keep);
            }
        }

        // Decompress raw deflate payload
        if (e.data_offset + e.comp_size > res_size || e.raw_size == 0) {
            post_log(hWnd, tr.log_error);
            return false;
        }
        uint8_t* raw_buf = (uint8_t*)HeapAlloc(GetProcessHeap(), 0, e.raw_size);
        if (!raw_buf) { post_log(hWnd, tr.log_error); return false; }

        size_t out_len = 0;
        bool inf_ok = inflate_raw(blob + e.data_offset, e.comp_size, raw_buf, e.raw_size, &out_len);
        if (!inf_ok || out_len != e.raw_size) {
            HeapFree(GetProcessHeap(), 0, raw_buf);
            post_log(hWnd, tr.log_error);
            return false;
        }

        // Verify SHA-256 integrity
        uint8_t digest[32];
        sha256_compute(raw_buf, e.raw_size, digest);
        if (!mem_eq(digest, e.sha256, 32)) {
            HeapFree(GetProcessHeap(), 0, raw_buf);
            post_log(hWnd, tr.log_error);
            return false;
        }
        post_log(hWnd, tr.log_verify_ok);

        // Write atomically via temp file + MoveFileExW
        wchar_t tmp_path[MAX_PATH * 2];
        wstr_copy(tmp_path, MAX_PATH * 2, dest_path);
        wstr_cat(tmp_path, MAX_PATH * 2, L".mw3ss.tmp");
        if (!write_all_file(tmp_path, raw_buf, e.raw_size)) {
            HeapFree(GetProcessHeap(), 0, raw_buf);
            post_log(hWnd, tr.log_error);
            return false;
        }
        HeapFree(GetProcessHeap(), 0, raw_buf);

        SetFileAttributesW(dest_path, FILE_ATTRIBUTE_NORMAL);
        if (!MoveFileExW(tmp_path, dest_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tmp_path);
            post_log(hWnd, tr.log_error);
            return false;
        }

        wchar_t line[MAX_PATH * 2];
        wstr_copy(line, MAX_PATH * 2, tr.log_extract_ok);
        wstr_cat(line, MAX_PATH * 2, L" (");
        wstr_cat(line, MAX_PATH * 2, rel_w);
        wstr_cat(line, MAX_PATH * 2, L")");
        post_log(hWnd, line);

        post_prog(hWnd, 20 + (int)((i + 1) * 55 / hdr->entry_count));
    }

    // Create shortcuts
    wchar_t iw5_exe[MAX_PATH * 2];
    path_join(iw5_exe, MAX_PATH * 2, target_dir, L"iw5sp.exe");
    const wchar_t* args_menu = L"+set r_displayMode windowed +set r_mode 1280x720 +set r_aaSamples 1 +set com_maxfps 120 +set r_vsync 0";
    const wchar_t* args_direct = L"+set r_displayMode windowed +set r_mode 1280x720 +set r_aaSamples 1 +set com_maxfps 0 +set r_vsync 0 +set splitscreen 1 +set solo_play 0 +set ui_online_coop 0 +set specialops 1 +set so_survival 1 +set ui_load_so_level so_survival_mp_paris +devmap so_survival_mp_paris";

    CoInitialize(nullptr);
    if (sc_game) {
        wchar_t sc1[MAX_PATH * 2], sc2[MAX_PATH * 2];
        wstr_copy(sc1, MAX_PATH * 2, target_dir); wstr_cat(sc1, MAX_PATH * 2, L"\\"); wstr_cat(sc1, MAX_PATH * 2, tr.sc_menu_name); wstr_cat(sc1, MAX_PATH * 2, L".lnk");
        wstr_copy(sc2, MAX_PATH * 2, target_dir); wstr_cat(sc2, MAX_PATH * 2, L"\\"); wstr_cat(sc2, MAX_PATH * 2, tr.sc_direct_name); wstr_cat(sc2, MAX_PATH * 2, L".lnk");
        create_shortcut(sc1, iw5_exe, args_menu, target_dir, tr.sc_menu_name);
        create_shortcut(sc2, iw5_exe, args_direct, target_dir, tr.sc_direct_name);
    }
    if (sc_desktop) {
        wchar_t desktop[MAX_PATH] = {0};
        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop))) {
            wchar_t sc1[MAX_PATH * 2], sc2[MAX_PATH * 2];
            wstr_copy(sc1, MAX_PATH * 2, desktop); wstr_cat(sc1, MAX_PATH * 2, L"\\"); wstr_cat(sc1, MAX_PATH * 2, tr.sc_menu_name); wstr_cat(sc1, MAX_PATH * 2, L".lnk");
            wstr_copy(sc2, MAX_PATH * 2, desktop); wstr_cat(sc2, MAX_PATH * 2, L"\\"); wstr_cat(sc2, MAX_PATH * 2, tr.sc_direct_name); wstr_cat(sc2, MAX_PATH * 2, L".lnk");
            create_shortcut(sc1, iw5_exe, args_menu, target_dir, tr.sc_menu_name);
            create_shortcut(sc2, iw5_exe, args_direct, target_dir, tr.sc_direct_name);
        }
    }
    if (sc_game || sc_desktop) post_log(hWnd, tr.log_shortcuts_ok);
    post_prog(hWnd, 85);

    // Copy self as uninstaller & register in Add/Remove Programs
    if (reg_uninst) {
        wchar_t self_exe[MAX_PATH * 2] = {0};
        GetModuleFileNameW(nullptr, self_exe, MAX_PATH * 2);
        wchar_t uninst_exe[MAX_PATH * 2];
        path_join(uninst_exe, MAX_PATH * 2, target_dir, L"MW3_SplitScreen_Uninstall.exe");
        if (lstrcmpiW(self_exe, uninst_exe) != 0) {
            CopyFileW(self_exe, uninst_exe, FALSE);
        }
        register_uninstaller(target_dir, uninst_exe);
        post_log(hWnd, tr.log_uninst_ok);
    }
    CoUninitialize();

    post_prog(hWnd, 100);
    post_log(hWnd, tr.log_done);
    return true;
}

static bool perform_uninstall(const wchar_t* target_dir, bool silent) {
    const LangStrings& tr = L();
    if (!silent) {
        if (MessageBoxW(nullptr, tr.msg_uninst_confirm, tr.app_title, MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return false;
        }
    }
    wchar_t backup_dir[MAX_PATH * 2];
    path_join(backup_dir, MAX_PATH * 2, target_dir, L"mw3_splitscreen_backup");

    static const wchar_t* files[] = { L"iw5sp.exe", L"splash.bmp", L"logo.bmp" };
    bool restored_any = false;
    for (int i = 0; i < 3; ++i) {
        wchar_t bak[MAX_PATH * 2], dst[MAX_PATH * 2];
        path_join(bak, MAX_PATH * 2, backup_dir, files[i]);
        path_join(dst, MAX_PATH * 2, target_dir, files[i]);
        if (file_exists(bak)) {
            SetFileAttributesW(dst, FILE_ATTRIBUTE_NORMAL);
            if (CopyFileW(bak, dst, FALSE)) {
                DeleteFileW(bak);
                restored_any = true;
            }
        }
    }
    RemoveDirectoryW(backup_dir);

    // Remove shortcuts created in any language
    wchar_t desktop[MAX_PATH] = {0};
    bool has_desk = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop));
    for (int li = 0; li < LANG_COUNT; ++li) {
        wchar_t p[MAX_PATH * 2];
        wstr_copy(p, MAX_PATH * 2, target_dir); wstr_cat(p, MAX_PATH * 2, L"\\"); wstr_cat(p, MAX_PATH * 2, g_langs[li].sc_menu_name); wstr_cat(p, MAX_PATH * 2, L".lnk"); DeleteFileW(p);
        wstr_copy(p, MAX_PATH * 2, target_dir); wstr_cat(p, MAX_PATH * 2, L"\\"); wstr_cat(p, MAX_PATH * 2, g_langs[li].sc_direct_name); wstr_cat(p, MAX_PATH * 2, L".lnk"); DeleteFileW(p);
        if (has_desk) {
            wstr_copy(p, MAX_PATH * 2, desktop); wstr_cat(p, MAX_PATH * 2, L"\\"); wstr_cat(p, MAX_PATH * 2, g_langs[li].sc_menu_name); wstr_cat(p, MAX_PATH * 2, L".lnk"); DeleteFileW(p);
            wstr_copy(p, MAX_PATH * 2, desktop); wstr_cat(p, MAX_PATH * 2, L"\\"); wstr_cat(p, MAX_PATH * 2, g_langs[li].sc_direct_name); wstr_cat(p, MAX_PATH * 2, L".lnk"); DeleteFileW(p);
        }
    }

    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MW3NativeSplitScreen");
    if (!silent) {
        MessageBoxW(nullptr, restored_any ? tr.msg_uninst_done : tr.msg_uninst_no_backup,
                    tr.app_title, MB_OK | MB_ICONINFORMATION);
    }
    return true;
}

static DWORD WINAPI install_thread_proc(LPVOID) {
    bool ok = perform_install(g_app.hWnd, g_app.target_dir, g_app.opt_replace_exe, g_app.opt_add_assets,
                              g_app.opt_sc_game, g_app.opt_sc_desktop, g_app.opt_register_uninst);
    PostMessageW(g_app.hWnd, WM_APP_DONE, ok ? 1 : 0, 0);
    return 0;
}

// ============================================================================
// Wizard GUI Layout & Localization Refresh
// ============================================================================
static void set_ctrl_font(HWND h, HFONT f) {
    if (h) SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
}

static void show_ctrl(HWND h, bool show) {
    if (h) ShowWindow(h, show ? SW_SHOW : SW_HIDE);
}

static void update_folder_status() {
    GetWindowTextW(g_app.hEditPath, g_app.target_dir, MAX_PATH * 2);
    int st = check_mw3_folder(g_app.target_dir);
    bool writable = (st > 0) ? can_write_dir(g_app.target_dir) : true;
    if (st == 2 && !writable) {
        SetWindowTextW(g_app.hLblDirStatus, L().status_need_admin);
        show_ctrl(g_app.hBtnAdmin, g_app.page == 1);
    } else if (st == 2) {
        SetWindowTextW(g_app.hLblDirStatus, g_app.auto_detected ? L().status_detected : L().status_valid);
        show_ctrl(g_app.hBtnAdmin, false);
    } else if (st == 1) {
        SetWindowTextW(g_app.hLblDirStatus, writable ? L().status_partial : L().status_need_admin);
        show_ctrl(g_app.hBtnAdmin, g_app.page == 1 && !writable);
    } else {
        SetWindowTextW(g_app.hLblDirStatus, L().status_invalid);
        show_ctrl(g_app.hBtnAdmin, false);
    }
    if (g_app.page == 1) {
        EnableWindow(g_app.hBtnNext, g_app.target_dir[0] != 0);
    }
}

static void apply_language_texts() {
    const LangStrings& tr = L();
    SetWindowTextW(g_app.hWnd, tr.app_title);

    SetWindowTextW(g_app.hBtnBack, tr.btn_back);
    SetWindowTextW(g_app.hBtnCancel, tr.btn_cancel);
    if (g_app.page == 2) SetWindowTextW(g_app.hBtnNext, tr.btn_install);
    else if (g_app.page == 4) SetWindowTextW(g_app.hBtnNext, tr.btn_finish);
    else SetWindowTextW(g_app.hBtnNext, tr.btn_next);

    // Page 0
    SetWindowTextW(g_app.hLblLang, tr.lbl_language);
    SetWindowTextW(g_app.hLblWelHead, tr.welcome_heading);
    SetWindowTextW(g_app.hLblWelBody, tr.welcome_body);
    SetWindowTextW(g_app.hBoxAlpha, tr.alpha_box_title);
    SetWindowTextW(g_app.hLblAlphaBody, tr.alpha_warning_body);
    SetWindowTextW(g_app.hChkAlpha, tr.chk_accept_alpha);

    // Page 1
    SetWindowTextW(g_app.hLblDirHead, tr.folder_heading);
    SetWindowTextW(g_app.hLblDirDesc, tr.folder_desc);
    SetWindowTextW(g_app.hLblDir, tr.lbl_folder);
    SetWindowTextW(g_app.hBtnBrowse, tr.btn_browse);
    SetWindowTextW(g_app.hBtnAdmin, tr.btn_admin);
    update_folder_status();

    // Page 2
    SetWindowTextW(g_app.hLblOptHead, tr.options_heading);
    SetWindowTextW(g_app.hLblOptDesc, tr.options_desc);
    SetWindowTextW(g_app.hOptExe, tr.opt_replace_exe);
    SetWindowTextW(g_app.hOptAssets, tr.opt_add_assets);
    SetWindowTextW(g_app.hOptScGame, tr.opt_shortcuts_game);
    SetWindowTextW(g_app.hOptScDesk, tr.opt_shortcuts_desktop);
    SetWindowTextW(g_app.hOptUninst, tr.opt_register_uninst);
    SetWindowTextW(g_app.hLblOptNote, tr.options_note);

    // Page 3
    SetWindowTextW(g_app.hLblProgHead, tr.prog_heading);
    SetWindowTextW(g_app.hLblProgDesc, tr.prog_desc);

    // Page 4
    SetWindowTextW(g_app.hLblFinHead, tr.finish_heading);
    SetWindowTextW(g_app.hLblFinBody, tr.finish_body);
    SetWindowTextW(g_app.hBoxCtrl, tr.controls_title);
    SetWindowTextW(g_app.hLblCtrlBody, tr.controls_body);
    SetWindowTextW(g_app.hChkDirect, tr.chk_launch_direct);
    SetWindowTextW(g_app.hChkMenu, tr.chk_launch_menu);

    InvalidateRect(g_app.hWnd, nullptr, TRUE);
}

static void switch_page(int p) {
    g_app.page = p;
    // Page 0
    show_ctrl(g_app.hLblLang, p == 0);
    show_ctrl(g_app.hComboLang, p == 0);
    show_ctrl(g_app.hLblWelHead, p == 0);
    show_ctrl(g_app.hLblWelBody, p == 0);
    show_ctrl(g_app.hBoxAlpha, p == 0);
    show_ctrl(g_app.hLblAlphaBody, p == 0);
    show_ctrl(g_app.hChkAlpha, p == 0);
    // Page 1
    show_ctrl(g_app.hLblDirHead, p == 1);
    show_ctrl(g_app.hLblDirDesc, p == 1);
    show_ctrl(g_app.hLblDir, p == 1);
    show_ctrl(g_app.hEditPath, p == 1);
    show_ctrl(g_app.hBtnBrowse, p == 1);
    show_ctrl(g_app.hLblDirStatus, p == 1);
    show_ctrl(g_app.hBtnAdmin, false);
    // Page 2
    show_ctrl(g_app.hLblOptHead, p == 2);
    show_ctrl(g_app.hLblOptDesc, p == 2);
    show_ctrl(g_app.hOptExe, p == 2);
    show_ctrl(g_app.hOptAssets, p == 2);
    show_ctrl(g_app.hOptScGame, p == 2);
    show_ctrl(g_app.hOptScDesk, p == 2);
    show_ctrl(g_app.hOptUninst, p == 2);
    show_ctrl(g_app.hLblOptNote, p == 2);
    // Page 3
    show_ctrl(g_app.hLblProgHead, p == 3);
    show_ctrl(g_app.hLblProgDesc, p == 3);
    show_ctrl(g_app.hProgBar, p == 3);
    show_ctrl(g_app.hEditLog, p == 3);
    // Page 4
    show_ctrl(g_app.hLblFinHead, p == 4);
    show_ctrl(g_app.hLblFinBody, p == 4);
    show_ctrl(g_app.hBoxCtrl, p == 4);
    show_ctrl(g_app.hLblCtrlBody, p == 4);
    show_ctrl(g_app.hChkDirect, p == 4);
    show_ctrl(g_app.hChkMenu, p == 4);

    // Navigation button states
    EnableWindow(g_app.hBtnBack, p == 1 || p == 2);
    EnableWindow(g_app.hBtnCancel, p < 3);
    if (p == 0) EnableWindow(g_app.hBtnNext, g_app.accepted_alpha);
    else if (p == 1) update_folder_status();
    else if (p == 2) EnableWindow(g_app.hBtnNext, TRUE);
    else if (p == 3) EnableWindow(g_app.hBtnNext, FALSE);
    else if (p == 4) EnableWindow(g_app.hBtnNext, TRUE);

    apply_language_texts();
}

static void relaunch_as_admin() {
    wchar_t self_exe[MAX_PATH * 2] = {0};
    GetModuleFileNameW(nullptr, self_exe, MAX_PATH * 2);
    wchar_t args[MAX_PATH * 3];
    wstr_copy(args, MAX_PATH * 3, L"/LANG=");
    wstr_cat(args, MAX_PATH * 3, L().code);
    if (g_app.target_dir[0]) {
        wstr_cat(args, MAX_PATH * 3, L" /D=\"");
        wstr_cat(args, MAX_PATH * 3, g_app.target_dir);
        wstr_cat(args, MAX_PATH * 3, L"\"");
    }
    if ((INT_PTR)ShellExecuteW(g_app.hWnd, L"runas", self_exe, args, nullptr, SW_SHOWNORMAL) > 32) {
        DestroyWindow(g_app.hWnd);
    }
}

static void browse_folder() {
    CoInitialize(nullptr);
    BROWSEINFOW bi;
    mw3_memset(&bi, 0, sizeof(bi));
    bi.hwndOwner = g_app.hWnd;
    bi.lpszTitle = L().browse_title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t path[MAX_PATH] = {0};
        if (SHGetPathFromIDListW(pidl, path)) {
            g_app.auto_detected = false;
            SetWindowTextW(g_app.hEditPath, path);
            update_folder_status();
        }
        CoTaskMemFree(pidl);
    }
    CoUninitialize();
}

static void append_log(const wchar_t* line) {
    int len = GetWindowTextLengthW(g_app.hEditLog);
    SendMessageW(g_app.hEditLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(g_app.hEditLog, EM_REPLACESEL, FALSE, (LPARAM)line);
    SendMessageW(g_app.hEditLog, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
}

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_app.hWnd = hWnd;
        // Choose crisp font available on XP (Tahoma) and Vista-11 (Segoe UI)
        OSVERSIONINFOW osv;
        osv.dwOSVersionInfoSize = sizeof(osv);
        const wchar_t* face = L"Tahoma";
        if (GetVersionExW(&osv) && osv.dwMajorVersion >= 6) face = L"Segoe UI";

        g_app.hFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
        g_app.hFontBold = CreateFontW(-13, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
        g_app.hFontTitle = CreateFontW(-20, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
        g_app.hBrushHeader = CreateSolidBrush(RGB(22, 34, 48));
        g_app.hBrushWarn = CreateSolidBrush(RGB(255, 246, 224));
        g_app.hBrushWhite = CreateSolidBrush(RGB(255, 255, 255));

        auto mk = [&](const wchar_t* cls, DWORD style, DWORD ex, int x, int y, int w, int h, int id) -> HWND {
            HWND c = CreateWindowExW(ex, cls, L"", style | WS_CHILD, x, y, w, h, hWnd, (HMENU)(INT_PTR)id, g_app.hInst, nullptr);
            set_ctrl_font(c, g_app.hFont);
            return c;
        };

        // Footer buttons (window client 620x460)
        g_app.hBtnBack = mk(L"BUTTON", BS_PUSHBUTTON | WS_VISIBLE, 0, 290, 416, 95, 28, ID_BTN_BACK);
        g_app.hBtnNext = mk(L"BUTTON", BS_DEFPUSHBUTTON | WS_VISIBLE, 0, 395, 416, 110, 28, ID_BTN_NEXT);
        g_app.hBtnCancel = mk(L"BUTTON", BS_PUSHBUTTON | WS_VISIBLE, 0, 515, 416, 85, 28, ID_BTN_CANCEL);

        // Page 0: Welcome + 12-Language Selector + Primitive Warning
        g_app.hLblLang = mk(L"STATIC", SS_LEFT, 0, 24, 82, 200, 22, 0);
        g_app.hComboLang = mk(L"COMBOBOX", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 230, 78, 220, 260, ID_COMBO_LANG);
        for (int i = 0; i < LANG_COUNT; ++i) {
            SendMessageW(g_app.hComboLang, CB_ADDSTRING, 0, (LPARAM)g_langs[i].native_name);
        }
        SendMessageW(g_app.hComboLang, CB_SETCURSEL, (WPARAM)g_app.lang_idx, 0);

        g_app.hLblWelHead = mk(L"STATIC", SS_LEFT, 0, 24, 118, 572, 24, 0);
        set_ctrl_font(g_app.hLblWelHead, g_app.hFontBold);
        g_app.hLblWelBody = mk(L"STATIC", SS_LEFT, 0, 24, 146, 572, 62, 0);
        g_app.hBoxAlpha = mk(L"BUTTON", BS_GROUPBOX, 0, 24, 214, 572, 134, 0);
        set_ctrl_font(g_app.hBoxAlpha, g_app.hFontBold);
        g_app.hLblAlphaBody = mk(L"STATIC", SS_LEFT, 0, 38, 238, 544, 100, 0);
        g_app.hChkAlpha = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, 360, 572, 26, ID_CHK_ALPHA);

        // Page 1: Folder selection
        g_app.hLblDirHead = mk(L"STATIC", SS_LEFT, 0, 24, 86, 572, 24, 0);
        set_ctrl_font(g_app.hLblDirHead, g_app.hFontBold);
        g_app.hLblDirDesc = mk(L"STATIC", SS_LEFT, 0, 24, 114, 572, 48, 0);
        g_app.hLblDir = mk(L"STATIC", SS_LEFT, 0, 24, 174, 572, 20, 0);
        g_app.hEditPath = mk(L"EDIT", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 24, 198, 462, 26, ID_EDIT_PATH);
        g_app.hBtnBrowse = mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, 0, 496, 197, 100, 28, ID_BTN_BROWSE);
        g_app.hLblDirStatus = mk(L"STATIC", SS_LEFT, 0, 24, 236, 572, 44, 0);
        set_ctrl_font(g_app.hLblDirStatus, g_app.hFontBold);
        g_app.hBtnAdmin = mk(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, 0, 24, 288, 260, 30, ID_BTN_ADMIN);
        SetWindowTextW(g_app.hEditPath, g_app.target_dir);

        // Page 2: Options
        g_app.hLblOptHead = mk(L"STATIC", SS_LEFT, 0, 24, 86, 572, 24, 0);
        set_ctrl_font(g_app.hLblOptHead, g_app.hFontBold);
        g_app.hLblOptDesc = mk(L"STATIC", SS_LEFT, 0, 24, 114, 572, 30, 0);
        g_app.hOptExe = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 32, 152, 560, 24, ID_OPT_REPLACE_EXE);
        g_app.hOptAssets = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 32, 184, 560, 24, ID_OPT_ADD_ASSETS);
        g_app.hOptScGame = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 32, 216, 560, 24, ID_OPT_SC_GAME);
        g_app.hOptScDesk = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 32, 248, 560, 24, ID_OPT_SC_DESKTOP);
        g_app.hOptUninst = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 32, 280, 560, 24, ID_OPT_UNINST);
        g_app.hLblOptNote = mk(L"STATIC", SS_LEFT, 0, 24, 322, 572, 56, 0);

        SendMessageW(g_app.hOptExe, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(g_app.hOptAssets, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(g_app.hOptScGame, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(g_app.hOptScDesk, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(g_app.hOptUninst, BM_SETCHECK, BST_CHECKED, 0);

        // Page 3: Progress
        g_app.hLblProgHead = mk(L"STATIC", SS_LEFT, 0, 24, 86, 572, 24, 0);
        set_ctrl_font(g_app.hLblProgHead, g_app.hFontBold);
        g_app.hLblProgDesc = mk(L"STATIC", SS_LEFT, 0, 24, 114, 572, 36, 0);
        g_app.hProgBar = mk(PROGRESS_CLASSW, PBS_SMOOTH, 0, 24, 158, 572, 24, ID_PROG_BAR);
        SendMessageW(g_app.hProgBar, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
        g_app.hEditLog = mk(L"EDIT", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
                            WS_EX_CLIENTEDGE, 24, 194, 572, 196, ID_EDIT_LOG);

        // Page 4: Finish
        g_app.hLblFinHead = mk(L"STATIC", SS_LEFT, 0, 24, 86, 572, 24, 0);
        set_ctrl_font(g_app.hLblFinHead, g_app.hFontBold);
        g_app.hLblFinBody = mk(L"STATIC", SS_LEFT, 0, 24, 114, 572, 46, 0);
        g_app.hBoxCtrl = mk(L"BUTTON", BS_GROUPBOX, 0, 24, 166, 572, 140, 0);
        set_ctrl_font(g_app.hBoxCtrl, g_app.hFontBold);
        g_app.hLblCtrlBody = mk(L"STATIC", SS_LEFT, 0, 38, 190, 544, 108, 0);
        g_app.hChkDirect = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, 320, 572, 24, ID_CHK_LAUNCH_DIRECT);
        g_app.hChkMenu = mk(L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, 350, 572, 24, ID_CHK_LAUNCH_MENU);
        SendMessageW(g_app.hChkDirect, BM_SETCHECK, BST_CHECKED, 0);

        switch_page(0);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);

        // Top dark banner
        RECT hdr_rc = {0, 0, rc.right, 66};
        FillRect(hdc, &hdr_rc, g_app.hBrushHeader);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 255, 255));
        HGDIOBJ old = SelectObject(hdc, g_app.hFontTitle);
        RECT t1 = {24, 10, rc.right - 24, 38};
        DrawTextW(hdc, L().header_title, -1, &t1, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        SelectObject(hdc, g_app.hFont);
        SetTextColor(hdc, RGB(186, 206, 224));
        RECT t2 = {24, 40, rc.right - 24, 60};
        DrawTextW(hdc, L().header_sub, -1, &t2, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        SelectObject(hdc, old);

        // Footer divider line
        RECT div_rc = {0, 404, rc.right, 405};
        FillRect(hdc, &div_rc, (HBRUSH)(COLOR_BTNSHADOW + 1));
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        HWND ctrl = (HWND)lParam;
        if (ctrl == g_app.hLblAlphaBody) {
            SetTextColor(hdc, RGB(130, 52, 0));
            SetBkMode(hdc, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        SetBkMode(hdc, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (id == ID_COMBO_LANG && code == CBN_SELCHANGE) {
            int sel = (int)SendMessageW(g_app.hComboLang, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < LANG_COUNT) {
                g_app.lang_idx = sel;
                apply_language_texts();
            }
        } else if (id == ID_CHK_ALPHA && code == BN_CLICKED) {
            g_app.accepted_alpha = (SendMessageW(g_app.hChkAlpha, BM_GETCHECK, 0, 0) == BST_CHECKED);
            EnableWindow(g_app.hBtnNext, g_app.accepted_alpha);
        } else if (id == ID_EDIT_PATH && code == EN_CHANGE) {
            g_app.auto_detected = false;
            update_folder_status();
        } else if (id == ID_BTN_BROWSE) {
            browse_folder();
        } else if (id == ID_BTN_ADMIN) {
            relaunch_as_admin();
        } else if (id == ID_CHK_LAUNCH_DIRECT && code == BN_CLICKED) {
            if (SendMessageW(g_app.hChkDirect, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                SendMessageW(g_app.hChkMenu, BM_SETCHECK, BST_UNCHECKED, 0);
            }
        } else if (id == ID_CHK_LAUNCH_MENU && code == BN_CLICKED) {
            if (SendMessageW(g_app.hChkMenu, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                SendMessageW(g_app.hChkDirect, BM_SETCHECK, BST_UNCHECKED, 0);
            }
        } else if (id == ID_BTN_BACK) {
            if (g_app.page > 0 && g_app.page < 3) switch_page(g_app.page - 1);
        } else if (id == ID_BTN_NEXT) {
            if (g_app.page == 0) {
                switch_page(1);
            } else if (g_app.page == 1) {
                GetWindowTextW(g_app.hEditPath, g_app.target_dir, MAX_PATH * 2);
                int st = check_mw3_folder(g_app.target_dir);
                if (st < 2) {
                    if (MessageBoxW(hWnd, L().msg_not_mw3_confirm, L().app_title, MB_YESNO | MB_ICONWARNING) != IDYES) {
                        return 0;
                    }
                }
                if (dir_exists(g_app.target_dir) && !can_write_dir(g_app.target_dir)) {
                    if (MessageBoxW(hWnd, L().msg_need_admin_prompt, L().app_title, MB_YESNO | MB_ICONWARNING) == IDYES) {
                        relaunch_as_admin();
                    }
                    return 0;
                }
                switch_page(2);
            } else if (g_app.page == 2) {
                g_app.opt_replace_exe = (SendMessageW(g_app.hOptExe, BM_GETCHECK, 0, 0) == BST_CHECKED);
                g_app.opt_add_assets = (SendMessageW(g_app.hOptAssets, BM_GETCHECK, 0, 0) == BST_CHECKED);
                g_app.opt_sc_game = (SendMessageW(g_app.hOptScGame, BM_GETCHECK, 0, 0) == BST_CHECKED);
                g_app.opt_sc_desktop = (SendMessageW(g_app.hOptScDesk, BM_GETCHECK, 0, 0) == BST_CHECKED);
                g_app.opt_register_uninst = (SendMessageW(g_app.hOptUninst, BM_GETCHECK, 0, 0) == BST_CHECKED);
                SetWindowTextW(g_app.hEditLog, L"");
                SendMessageW(g_app.hProgBar, PBM_SETPOS, 0, 0);
                g_app.install_running = true;
                switch_page(3);
                HANDLE hThread = CreateThread(nullptr, 0, install_thread_proc, nullptr, 0, nullptr);
                if (hThread) CloseHandle(hThread);
            } else if (g_app.page == 4) {
                bool launch_direct = (SendMessageW(g_app.hChkDirect, BM_GETCHECK, 0, 0) == BST_CHECKED);
                bool launch_menu = (SendMessageW(g_app.hChkMenu, BM_GETCHECK, 0, 0) == BST_CHECKED);
                if (g_app.install_succeeded && (launch_direct || launch_menu)) {
                    wchar_t iw5[MAX_PATH * 2];
                    path_join(iw5, MAX_PATH * 2, g_app.target_dir, L"iw5sp.exe");
                    const wchar_t* args = launch_direct
                        ? L"+set r_displayMode windowed +set r_mode 1280x720 +set r_aaSamples 1 +set com_maxfps 0 +set r_vsync 0 +set splitscreen 1 +set solo_play 0 +set ui_online_coop 0 +set specialops 1 +set so_survival 1 +set ui_load_so_level so_survival_mp_paris +devmap so_survival_mp_paris"
                        : L"+set r_displayMode windowed +set r_mode 1280x720 +set r_aaSamples 1 +set com_maxfps 120 +set r_vsync 0";
                    ShellExecuteW(nullptr, L"open", iw5, args, g_app.target_dir, SW_SHOWNORMAL);
                }
                DestroyWindow(hWnd);
            }
        } else if (id == ID_BTN_CANCEL) {
            if (!g_app.install_running) {
                if (MessageBoxW(hWnd, L().msg_cancel_confirm, L().app_title, MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    DestroyWindow(hWnd);
                }
            }
        }
        return 0;
    }
    case WM_APP_PROGRESS:
        SendMessageW(g_app.hProgBar, PBM_SETPOS, wParam, 0);
        return 0;
    case WM_APP_LOG: {
        wchar_t* text = (wchar_t*)lParam;
        if (text) {
            append_log(text);
            HeapFree(GetProcessHeap(), 0, text);
        }
        return 0;
    }
    case WM_APP_DONE:
        g_app.install_running = false;
        g_app.install_succeeded = (wParam != 0);
        if (g_app.install_succeeded) {
            switch_page(4);
        } else {
            EnableWindow(g_app.hBtnBack, TRUE);
            EnableWindow(g_app.hBtnCancel, TRUE);
            MessageBoxW(hWnd, L().msg_install_failed, L().app_title, MB_OK | MB_ICONERROR);
        }
        return 0;
    case WM_CLOSE:
        if (g_app.install_running) return 0;
        if (g_app.page == 4 || MessageBoxW(hWnd, L().msg_cancel_confirm, L().app_title, MB_YESNO | MB_ICONQUESTION) == IDYES) {
            DestroyWindow(hWnd);
        }
        return 0;
    case WM_DESTROY:
        if (g_app.hFont) DeleteObject(g_app.hFont);
        if (g_app.hFontBold) DeleteObject(g_app.hFontBold);
        if (g_app.hFontTitle) DeleteObject(g_app.hFontTitle);
        if (g_app.hBrushHeader) DeleteObject(g_app.hBrushHeader);
        if (g_app.hBrushWarn) DeleteObject(g_app.hBrushWarn);
        if (g_app.hBrushWhite) DeleteObject(g_app.hBrushWhite);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ============================================================================
// Entry Point (_WinMainCRTStartup@0, -nostdlib XP-11)
// ============================================================================
extern "C" void __stdcall WinMainCRTStartup() {
    mw3_memset(&g_app, 0, sizeof(g_app));
    g_app.hInst = GetModuleHandleW(nullptr);
    g_app.lang_idx = detect_default_lang(GetUserDefaultUILanguage());
    g_app.opt_replace_exe = true;
    g_app.opt_add_assets = true;
    g_app.opt_sc_game = true;
    g_app.opt_sc_desktop = true;
    g_app.opt_register_uninst = true;

    bool silent = false;
    bool uninstall_mode = false;
    bool has_cli_dir = false;

    wchar_t self_exe[MAX_PATH * 2] = {0};
    GetModuleFileNameW(nullptr, self_exe, MAX_PATH * 2);
    if (wstr_icontains(self_exe, L"Uninstall")) {
        uninstall_mode = true;
        path_dirname(g_app.target_dir, MAX_PATH * 2, self_exe);
        has_cli_dir = true;
    }

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (lstrcmpiW(argv[i], L"/S") == 0 || lstrcmpiW(argv[i], L"--silent") == 0) {
                silent = true;
            } else if (lstrcmpiW(argv[i], L"/UNINSTALL") == 0 || lstrcmpiW(argv[i], L"--uninstall") == 0) {
                uninstall_mode = true;
            } else if ((argv[i][0] == L'/' || argv[i][0] == L'-') &&
                       (argv[i][1] == L'D' || argv[i][1] == L'd') && argv[i][2] == L'=') {
                wstr_copy(g_app.target_dir, MAX_PATH * 2, argv[i] + 3);
                has_cli_dir = true;
            } else if (wstr_icontains(argv[i], L"/LANG=")) {
                const wchar_t* code = argv[i] + 6;
                for (int li = 0; li < LANG_COUNT; ++li) {
                    if (lstrcmpiW(code, g_langs[li].code) == 0) { g_app.lang_idx = li; break; }
                }
            }
        }
        LocalFree(argv);
    }

    if (uninstall_mode) {
        if (!has_cli_dir) path_dirname(g_app.target_dir, MAX_PATH * 2, self_exe);
        bool ok = perform_uninstall(g_app.target_dir, silent);
        ExitProcess(ok ? 0 : 1);
    }

    if (silent) {
        if (!has_cli_dir) autodetect_mw3_path(g_app.target_dir, MAX_PATH * 2);
        bool ok = g_app.target_dir[0] != 0 &&
                  perform_install(nullptr, g_app.target_dir, true, true, true, false, true);
        ExitProcess(ok ? 0 : 1);
    }

    if (!has_cli_dir) {
        g_app.auto_detected = autodetect_mw3_path(g_app.target_dir, MAX_PATH * 2);
    }

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc;
    mw3_memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_app.hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"MW3NativeSplitScreenSetupWnd";
    RegisterClassExW(&wc);

    RECT wr = {0, 0, 620, 460};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&wr, style, FALSE);
    int win_w = wr.right - wr.left;
    int win_h = wr.bottom - wr.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;

    HWND hWnd = CreateWindowExW(0, wc.lpszClassName, L().app_title, style,
                                sx, sy, win_w, win_h, nullptr, nullptr, g_app.hInst, nullptr);
    ShowWindow(hWnd, SW_SHOWNORMAL);
    UpdateWindow(hWnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hWnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    ExitProcess(0);
}
