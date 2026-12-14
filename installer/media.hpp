#pragma once

struct Media {
    const wchar_t* name;
    int base, audio;
    DWORD size, offset;
    uint8_t digest[32];
};
#include "media.h"

static wchar_t audio_source[MAX_PATH];
static constexpr int media_count = sizeof(media)/sizeof(media[0]);
static constexpr int media_changes = 2 * (media_count + 1);
static const wchar_t* const voice_names[] = {L"mw3ss_spanish.bin", L"mw3ss_english.bin"};

static bool ordinary(const wchar_t* path) {
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}

// A local build can carry a large offline volume after the PE sections. Never
// map the volume into the x86 address space or duplicate it in the uninstaller.
static DWORD core_size() {
    auto start = reinterpret_cast<const uint8_t*>(g_app.hInst);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(start + reinterpret_cast<const IMAGE_DOS_HEADER*>(start)->e_lfanew);
    auto section = IMAGE_FIRST_SECTION(nt);
    DWORD end = 0;
    for (unsigned i=0; i<nt->FileHeader.NumberOfSections; ++i) {
        DWORD pos = section[i].PointerToRawData + section[i].SizeOfRawData;
        if (pos > end) end = pos;
    }
    return end;
}

static bool read_at(const wchar_t* path, DWORD offset, void* bytes, DWORD size) {
    HANDLE in = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER pos = {};
    pos.QuadPart = offset;
    DWORD got = 0;
    bool ok = SetFilePointerEx(in,pos,nullptr,FILE_BEGIN) && ReadFile(in,bytes,size,&got,nullptr) && got==size;
    CloseHandle(in);
    return ok;
}

static bool stream_part(const wchar_t* path, DWORD offset, DWORD size, const wchar_t* dest,
                        const uint8_t* expected) {
    HANDLE in = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (in == INVALID_HANDLE_VALUE) return false;
    HANDLE out = CreateFileW(dest, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    LARGE_INTEGER pos = {};
    pos.QuadPart = offset;
    bool ok = out != INVALID_HANDLE_VALUE && SetFilePointerEx(in,pos,nullptr,FILE_BEGIN);
    static uint8_t buf[256*1024];
    Sha256Ctx ctx;
    sha256_init(&ctx);
    while (ok && size) {
        DWORD got, sent, chunk = size > sizeof(buf) ? sizeof(buf) : size;
        ok = ReadFile(in,buf,chunk,&got,nullptr) && got==chunk &&
             WriteFile(out,buf,chunk,&sent,nullptr) && sent==chunk;
        if (ok && !expected) sha256_update(&ctx,buf,chunk);
        size -= chunk;
    }
    if (ok) ok = FlushFileBuffers(out) != FALSE;
    CloseHandle(in);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    uint8_t digest[32];
    if (!expected) { sha256_final(&ctx,digest); expected=digest; }
    return ok && matches(dest,expected);
}

static int language_base(const wchar_t* root) {
    wchar_t path[MAX_PATH];
    path_join(path,MAX_PATH,root,L"localization.txt");
    uint8_t line[16]={};
    WIN32_FILE_ATTRIBUTE_DATA header = {};
    if (!ordinary(path) || !GetFileAttributesExW(path,GetFileExInfoStandard,&header) ||
        header.nFileSizeHigh || header.nFileSizeLow<7 ||
        !read_at(path,0,line,header.nFileSizeLow<11 ? header.nFileSizeLow : 11)) return -1;
    unsigned off = line[0]==0xef && line[1]==0xbb && line[2]==0xbf ? 3 : 0;
    if (off && header.nFileSizeLow<10) return -1;
    for (unsigned i=off;i<off+7;i++) if (line[i]>='A' && line[i]<='Z') line[i]+=32;
    if (header.nFileSizeLow>off+7 && line[off+7]!='\r' && line[off+7]!='\n') return -1;
    int id=mem_eq(line+off,"english",7) ? 0 : mem_eq(line+off,"spanish",7) ? 1 : -1;
    if (id<0) return -1;
    path_join(path,MAX_PATH,root,id ? L"zone\\spanish\\code_post_gfx.ff" : L"zone\\english\\code_post_gfx.ff");
    return ordinary(path) && matches(path,zone_hash[id]) ? id : -1;
}

// Ownership receipts live alongside the original executable. A pre-existing
// bank never receives one, even when its content matches exactly.
static bool receipt(const wchar_t* backup, const wchar_t* name, const uint8_t* digest,
                    Change* changes, int& n) {
    uint8_t hash[32];
    sha256_compute(digest,32,hash);
    Change& file=changes[n++];
    return file.prepare(backup,name) && file.write(digest,32,hash);
}

static bool owned(const wchar_t* backup, const wchar_t* name, const uint8_t* digest) {
    wchar_t path[MAX_PATH];
    path_join(path,MAX_PATH,backup,name);
    uint8_t hash[32];
    sha256_compute(digest,32,hash);
    return ordinary(path) && matches(path,hash);
}

static bool stage_media(HWND window, const wchar_t* root, const wchar_t* backup, Change* changes, int& n) {
    wchar_t self[MAX_PATH], main[MAX_PATH], path[MAX_PATH], source[MAX_PATH];
    DWORD len = GetModuleFileNameW(nullptr,self,MAX_PATH);
    WIN32_FILE_ATTRIBUTE_DATA attr;
    if (!len || len>=MAX_PATH || !GetFileAttributesExW(self,GetFileExInfoStandard,&attr) || attr.nFileSizeHigh)
        return false;
    DWORD core = core_size();
    bool full = attr.nFileSizeLow == core + media_size;
    if (!core || (!full && attr.nFileSizeLow != core)) return false;
    int base = language_base(root);
    if (base<0) return !full && !audio_source[0];
    path_join(main,MAX_PATH,root,L"main");
    if (!plain_folder(main,false)) return false;
    if (!full && !audio_source[0]) {
        // Automatic recognition of an existing bilingual installation.
        for (const auto& item:media) if (item.audio) {
            path_join(path,MAX_PATH,main,item.name);
            if (!ordinary(path)) return true;
        }
    }
    if (audio_source[0] && (full || !plain_folder(audio_source,false))) return false;
    int index=0;
    uint8_t prior[32];
    sha256_compute(voice_only[base],96,prior);
    for (const auto& item:media) {
        if (!item.audio && (!full || item.base!=base)) continue;
        const wchar_t* dir=item.audio ? main : root;
        path_join(path,MAX_PATH,dir,item.name);
        post_log(window,item.name);
        post_prog(window,56+(++index*17)/39);
        bool exists = file_exists(path);
        if (exists) {
            if (!ordinary(path)) return false;
            if (matches(path,item.digest)) continue;
            if (!full && !audio_source[0]) return true;
            if (item.audio || lstrcmpiW(item.name,voice_names[base]) ||
                !owned(backup,item.name,prior) || !matches(path,prior)) return false;
        }
        Change& file=changes[n++];
        if (!file.prepare(dir,item.name)) return false;
        if (full) {
            if (!stream_part(self,core+item.offset,item.size,file.staged,item.digest)) return false;
        } else {
            if (item.base==base || !audio_source[0]) return false;
            path_join(source,MAX_PATH,audio_source,item.name);
            if (!ordinary(source) || !CopyFileW(source,file.staged,FALSE) || !matches(file.staged,item.digest)) return false;
        }
        if (!receipt(backup,item.name,item.digest,changes,n)) return false;
    }
    if (!full) {
        path_join(path,MAX_PATH,root,voice_names[base]);
        if (file_exists(path)) {
            if (!ordinary(path)) return false;
            if (matches(path,prior) || !audio_source[0]) return true;
            for (const auto& item:media)
                if (!item.audio && item.base==base && !lstrcmpiW(item.name,voice_names[base]))
                    return matches(path,item.digest);
            return false;
        }
        Change& file=changes[n++];
        if (!file.prepare(root,voice_names[base]) || !file.write(voice_only[base],96,prior) ||
            !receipt(backup,voice_names[base],prior,changes,n)) return false;
    }
    return true;
}

static bool remove_owned(const wchar_t* dir,const wchar_t* backup,const wchar_t* name,const uint8_t* digest) {
    if (!owned(backup,name,digest)) return true;
    wchar_t path[MAX_PATH], marker[MAX_PATH];
    path_join(path,MAX_PATH,dir,name);
    path_join(marker,MAX_PATH,backup,name);
    if (file_exists(path) && (!ordinary(path) || !matches(path,digest))) return true;
    return (!file_exists(path) || DeleteFileW(path)) && DeleteFileW(marker);
}

static bool remove_media(const wchar_t* root,const wchar_t* backup) {
    wchar_t main[MAX_PATH];
    path_join(main,MAX_PATH,root,L"main");
    for (const auto& item:media) {
        if (item.audio && !plain_folder(main,false)) continue;
        if (!remove_owned(item.audio ? main : root,backup,item.name,item.digest)) return false;
    }
    for (int i=0;i<2;i++) {
        uint8_t digest[32];
        sha256_compute(voice_only[i],96,digest);
        if (!remove_owned(root,backup,voice_names[i],digest)) return false;
    }
    return true;
}
