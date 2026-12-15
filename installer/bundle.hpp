#pragma once

struct Component {
    const wchar_t* name;
    int resource;
    DWORD size;
    uint8_t digest[32];
};
#include "bundle.h" // Generated from the release allowlist, never from a destination directory.

static bool hash_file(const wchar_t* path, uint8_t digest[32]) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    Sha256Ctx ctx;
    sha256_init(&ctx);
    static uint8_t block[32768];
    DWORD count;
    bool ok;
    do {
        ok = ReadFile(file, block, sizeof(block), &count, nullptr) != FALSE;
        if (ok && count) sha256_update(&ctx, block, count);
    } while (ok && count);
    CloseHandle(file);
    if (ok) sha256_final(&ctx, digest);
    return ok;
}

static bool matches(const wchar_t* path, const uint8_t digest[32]) {
    uint8_t found[32];
    return hash_file(path, found) && mem_eq(found, digest, 32);
}

static bool recognized_game(const wchar_t* path) {
    uint8_t found[32];
    if (!hash_file(path, found)) return false;
    for (const auto& digest : known_builds)
        if (mem_eq(found, digest, 32)) return true;
    return false;
}

static bool plain_folder(const wchar_t* path, bool create) {
    if (create && !dir_exists(path) && !CreateDirectoryW(path, nullptr)) return false;
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attr & FILE_ATTRIBUTE_REPARSE_POINT);
}

// Stage all files before publishing anything. Keep a same-volume undo copy until
// the new executable, written last, has also been verified on disk.
struct Change {
    wchar_t path[MAX_PATH], staged[MAX_PATH], undo[MAX_PATH], original[MAX_PATH];
    bool applied, saved;

    bool prepare(const wchar_t* dir, const wchar_t* name, const wchar_t* originals = nullptr) {
        path_join(path, MAX_PATH, dir, name);
        DWORD attr = GetFileAttributesW(path);
        if (attr != INVALID_FILE_ATTRIBUTES) {
            if (attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY))
                return false;
            if (!GetTempFileNameW(dir, L"m3u", 0, undo) || !CopyFileW(path, undo, FALSE)) return false;
            if (originals) {
                path_join(original, MAX_PATH, originals, name);
                if (!file_exists(original)) {
                    if (!CopyFileW(path, original, TRUE)) return false;
                    saved = true;
                }
            }
        } else if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        return GetTempFileNameW(dir, L"m3s", 0, staged) != 0;
    }

    bool write(const uint8_t* bytes, DWORD size, const uint8_t* digest) {
        return write_all_file(staged, bytes, size) && matches(staged, digest);
    }

    bool apply() {
        applied = MoveFileExW(staged, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        return applied;
    }

    void finish(bool success) {
        if (!success && applied) {
            if (undo[0]) {
                if (!MoveFileExW(undo, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                    return; // Retain the recovery copy if another process locked the destination.
            } else DeleteFileW(path);
        }
        if (!success && saved) DeleteFileW(original);
        if (undo[0]) DeleteFileW(undo);
        if (!applied && staged[0]) DeleteFileW(staged);
    }
};

template<class Item>
static bool unpack(const Item& item, Change& file) {
    auto resource = FindResourceW(g_app.hInst, MAKEINTRESOURCEW(item.resource), RT_RCDATA);
    if (!resource) return false;
    auto data = static_cast<const uint8_t*>(LockResource(LoadResource(g_app.hInst, resource)));
    auto decoded = static_cast<uint8_t*>(HeapAlloc(GetProcessHeap(), 0, item.size));
    size_t count = 0;
    bool ok = data && decoded && inflate_raw(data, SizeofResource(g_app.hInst, resource),
                                            decoded, item.size, &count) && count == item.size &&
              file.write(decoded, item.size, item.digest);
    if (decoded) HeapFree(GetProcessHeap(), 0, decoded);
    return ok;
}

static const wchar_t uninstaller[] = L"MW3_SplitScreen_Uninstall.exe";
static const wchar_t backup_name[] = L"mw3_splitscreen_backup";
static const wchar_t pads_name[] = L"mw3-pads";
static const wchar_t game_name[] = L"iw5sp.exe";

#include "media.hpp"

static bool install_files(HWND window, const wchar_t* target, const wchar_t* backup_dir,
                          bool restore_assets, bool include_uninstaller) {
    HRSRC resource = FindResourceW(g_app.hInst, MAKEINTRESOURCEW(RES_PAYLOAD_ID), RT_RCDATA);
    if (!resource) return false;
    const DWORD size = SizeofResource(g_app.hInst, resource);
    auto bytes = static_cast<const uint8_t*>(LockResource(LoadResource(g_app.hInst, resource)));
    if (!bytes || size <= sizeof(PayloadHeader)) return false;
    const auto& header = *reinterpret_cast<const PayloadHeader*>(bytes);
    if (header.magic != PAYLOAD_MAGIC || header.version != 2 || !header.stock_size ||
        header.patched_size < header.stock_size || header.patched_size > 64*1024*1024 ||
        !mem_eq(header.stock_sha256, known_builds[0], 32) ||
        !mem_eq(header.patched_sha256, known_builds[1], 32)) return false;

    wchar_t dest[MAX_PATH], backup[MAX_PATH], pads[MAX_PATH], originals[MAX_PATH];
    path_join(dest, MAX_PATH, target, game_name);
    path_join(backup, MAX_PATH, backup_dir, game_name);
    path_join(pads, MAX_PATH, target, pads_name);
    path_join(originals, MAX_PATH, backup_dir, pads_name);
    bool have_backup = file_exists(backup);
    if (!recognized_game(dest) || !plain_folder(backup_dir, true)) return false;

    auto stock = static_cast<uint8_t*>(HeapAlloc(GetProcessHeap(), 0, header.stock_size));
    auto result = static_cast<uint8_t*>(HeapAlloc(GetProcessHeap(), 0, header.patched_size));
    size_t count = 0;
    bool ok = stock && result && read_stock(have_backup ? backup : dest, stock, header) &&
              inflate_raw(bytes + sizeof(header), size - sizeof(header), result, header.patched_size, &count) &&
              count == header.patched_size;

    static Change changes[sizeof(components)/sizeof(components[0]) + media_changes + 4]; // bitmaps, uninstaller, game
    mw3_memset(changes, 0, sizeof(changes));
    int n = 0;
    const bool had_pads = dir_exists(pads), had_originals = dir_exists(originals);
    if (ok) {
        for (DWORD i = 0; i < header.stock_size; ++i) result[i] ^= stock[i];
        ok = plain_folder(pads, true) && plain_folder(originals, true);
    }
    for (const auto& item : components) {
        if (!ok) break;
        wchar_t path[MAX_PATH];
        path_join(path, MAX_PATH, pads, item.name);
        // Preserve per-device settings, including future keys unknown to this build.
        if (!lstrcmpiW(item.name, L"pads.ini") && file_exists(path)) continue;
        if (matches(path, item.digest)) continue;
        post_log(window, item.name);
        Change& change = changes[n++];
        ok = change.prepare(pads, item.name, originals) && unpack(item, change);
        post_prog(window, 15 + n * 4);
    }
    if (ok) ok = stage_media(window,target,backup_dir,changes,n);
    if (ok && restore_assets) {
        const wchar_t* assets[] = {L"splash.bmp", L"logo.bmp"};
        for (auto name : assets) {
            wchar_t source[MAX_PATH], path[MAX_PATH];
            path_join(source, MAX_PATH, backup_dir, name);
            path_join(path, MAX_PATH, target, name);
            if (file_exists(path) || !file_exists(source)) continue;
            Change& change = changes[n++];
            ok = change.prepare(target, name) && CopyFileW(source, change.staged, FALSE);
            if (!ok) break;
        }
    }
    if (ok && include_uninstaller) {
        wchar_t self[MAX_PATH], path[MAX_PATH];
        DWORD length = GetModuleFileNameW(nullptr, self, MAX_PATH);
        path_join(path, MAX_PATH, target, uninstaller);
        ok = length && length < MAX_PATH;
        if (ok && lstrcmpiW(self, path)) {
            Change& change = changes[n++];
            ok = change.prepare(target, uninstaller) && stream_part(self,0,core_size(),change.staged,nullptr);
        }
    }
    if (ok) {
        Change& game = changes[n++];
        ok = game.prepare(target, game_name) && game.write(result, header.patched_size, header.patched_sha256);
    }
    if (ok) {
        post_log(window, L().log_verify_ok);
        ok = have_backup || (publish_bytes(backup_dir, backup, stock, header.stock_size, false)
                             && matches(backup, known_builds[0]));
        if (ok) post_log(window, have_backup ? L().log_backup_keep : L().log_backup_ok);
    }
    if (result) HeapFree(GetProcessHeap(), 0, result);
    if (stock) HeapFree(GetProcessHeap(), 0, stock);
    for (int i = 0; ok && i < n; ++i) ok = changes[i].apply();
    while (n) changes[--n].finish(ok);
    if (!had_originals) RemoveDirectoryW(originals); // Only succeeds for an empty directory.
    if (!ok && !had_pads) RemoveDirectoryW(pads);
    return ok;
}

static bool restore_files(const wchar_t* target) {
    if (lstrlenW(target) > MAX_PATH - 64) return false;
    wchar_t backup_dir[MAX_PATH], dest[MAX_PATH], backup[MAX_PATH], pads[MAX_PATH], originals[MAX_PATH];
    path_join(backup_dir, MAX_PATH, target, backup_name);
    path_join(dest, MAX_PATH, target, game_name);
    path_join(backup, MAX_PATH, backup_dir, game_name);
    path_join(pads, MAX_PATH, target, pads_name);
    path_join(originals, MAX_PATH, backup_dir, pads_name);
    if (!plain_folder(backup_dir, false) || !matches(backup, known_builds[0]) ||
        (file_exists(dest) && !recognized_game(dest)) ||
        (dir_exists(pads) && !plain_folder(pads, false)) ||
        (dir_exists(originals) && !plain_folder(originals, false))) return false;

    Change game = {};
    bool ok = game.prepare(target, game_name) && CopyFileW(backup, game.staged, FALSE) &&
              matches(game.staged, known_builds[0]) && game.apply();
    game.finish(ok);
    if (!ok) return false;
    for (const auto& item : components) {
        // User preferences persist across uninstall and reinstall.
        if (!lstrcmpiW(item.name, L"pads.ini")) continue;
        wchar_t path[MAX_PATH], saved[MAX_PATH];
        path_join(path, MAX_PATH, pads, item.name);
        path_join(saved, MAX_PATH, originals, item.name);
        if (file_exists(path) && !matches(path, item.digest)) continue;
        if (file_exists(saved)) {
            if (!MoveFileExW(saved, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ok = false;
        } else if (file_exists(path) && !DeleteFileW(path)) ok = false;
    }
    if (!ok || !remove_media(target,backup_dir) || !DeleteFileW(backup)) return false;
    RemoveDirectoryW(originals);
    RemoveDirectoryW(backup_dir);
    RemoveDirectoryW(pads);
    wchar_t self[MAX_PATH], path[MAX_PATH];
    uint8_t digest[32];
    path_join(path, MAX_PATH, target, uninstaller);
    DWORD length = GetModuleFileNameW(nullptr, self, MAX_PATH);
    if (length && length < MAX_PATH && lstrcmpiW(self, path) && file_exists(path) &&
        hash_file(self, digest) && matches(path, digest)) DeleteFileW(path);
    return true;
}

// Shell links expand 8.3 aliases. Compare both paths in the same form,
// including when the destination was supplied through a short TEMP path.
static bool same_location(const wchar_t* a, const wchar_t* b) {
    if (!lstrcmpiW(a, b)) return true;
    wchar_t full[MAX_PATH], first[MAX_PATH], second[MAX_PATH];
    DWORD n = GetFullPathNameW(a, MAX_PATH, full, nullptr);
    if (!n || n >= MAX_PATH) return false;
    n = GetLongPathNameW(full, first, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    n = GetFullPathNameW(b, MAX_PATH, full, nullptr);
    if (!n || n >= MAX_PATH) return false;
    n = GetLongPathNameW(full, second, MAX_PATH);
    return n && n < MAX_PATH && !lstrcmpiW(first, second);
}

// A second installation can have shortcuts under the same localized names.
static bool links_to(const wchar_t* path, const wchar_t* target) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, (void**)&link))) return false;
    IPersistFile* file = nullptr;
    bool ok = false;
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, (void**)&file))) {
        wchar_t actual[MAX_PATH] = {};
        ok = SUCCEEDED(file->Load(path, STGM_READ)) &&
             link->GetPath(actual, MAX_PATH, nullptr, SLGP_RAWPATH) == S_OK &&
             same_location(target, actual);
        file->Release();
    }
    link->Release();
    return ok;
}

static void remove_links(const wchar_t* dir, const wchar_t* target) {
    for (int i = 0; i < LANG_COUNT; ++i) {
        const wchar_t* names[] = {g_langs[i].sc_menu_name, g_langs[i].sc_direct_name};
        const wchar_t* suffixes[] = {L".lnk", alt_link_suffix, L" (1.2.4).lnk", L" (1.2.3).lnk", L" (1.2.2).lnk", L" (1.2.1).lnk", L" (1.2.0).lnk", L" (1.1.0).lnk", L" (1.0.0).lnk"};
        for (auto name : names) {
            for (auto suffix : suffixes) {
                wchar_t link[MAX_PATH * 2];
                path_join(link, MAX_PATH * 2, dir, name);
                wstr_cat(link, MAX_PATH * 2, suffix);
                if (file_exists(link) && links_to(link, target)) DeleteFileW(link);
            }
        }
    }
}
