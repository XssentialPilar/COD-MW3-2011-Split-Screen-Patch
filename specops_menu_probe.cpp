// Runs on the original UI thread just before a menu opens, plus every UI frame.
// Implements:
// - Full Special Ops Profile Manager (Create / Select / Delete / Safe Atomic Per-Profile Saves)
//   appearing immediately upon clicking Special Ops
// - Complete decoupling of Solo Play vs Split Screen (splitSessionActive at +64)
// - Native Xbox (XInput) + PlayStation (DS3/DS4/DualSense via winmm) + Keyboard (Tab) join support
using U32 = unsigned int;
using U16 = unsigned short;
using Byte = unsigned char;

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

namespace {
constexpr U32 originalCount = 81;
constexpr U32 firstButton = 16;
constexpr U32 itemsPerRow = 4;
constexpr U32 splitRow = 3;
constexpr U32 insertAt = firstButton + splitRow * itemsPerRow;
constexpr U32 lastButtonEnd = 52;
constexpr U32 separator = 15;
constexpr U32 menuItemCount = 0xA8;
constexpr U32 menuItems = 0xAC;
constexpr U32 menuSize = 0xB0;
constexpr U32 menuDataSize = 0xD0;
constexpr U32 menuOnOpen = 0x18;
constexpr U32 menuOnRequestClose = 0x1C;
constexpr U32 menuOnClose = 0x20;
constexpr U32 menuOnEscape = 0x24;
constexpr U32 menuKeyHandlers = 0x2C;
constexpr U32 contextAddress = 0x1C00458;
constexpr U32 menuList = 0x38;
constexpr U32 menuListCount = 0xA38;
constexpr U32 menuStack = 0xA3C;
constexpr U32 menuStackCount = 0xA7C;
constexpr U32 itemSize = 0x180;
constexpr U32 itemRectY = 0x08;
constexpr U32 itemClientRectY = 0x1C;
constexpr U32 itemType = 0xB8;
constexpr U32 itemParent = 0xEC;
constexpr U32 itemAction = 0x100;
constexpr U32 itemFocus = 0x108;
constexpr U32 itemFloatCount = 0x13C;
constexpr U32 itemFloats = 0x140;
constexpr U32 itemVisibleExpression = 0x144;
constexpr U32 itemTextExpression = 0x14C;
constexpr U32 itemMaterialExpression = 0x150;
constexpr U32 itemMaterial = 0xA0;
constexpr U32 itemTextAlignment = 0xC8;
constexpr U32 textPanelHeading = 9;
constexpr U32 textPanelFirstButton = 10;
constexpr U32 textPanelFirstLabel = 11;
constexpr U32 textPanelSecondButton = 12;
constexpr U32 statementSize = 0x50;

constexpr U32 MAX_PROFILES = 8;
constexpr U32 PROFILE_DB_MAGIC = 0x33574D50u; // "PMW3"

struct Token {
    U32 kind;
    U32 type;
    U32 data;
};

struct Statement {
    U32 count;
    const Token* tokens;
};

struct FloatExpression {
    U32 field;
    const Statement* statement;
};

struct Rect {
    float x, y, width, height;
    Byte horizontal, vertical;
};
static_assert(sizeof(Rect) == 0x14);

struct Handler {
    const void* data;
    U32 type;
};

struct HandlerSet {
    U32 count;
    const Handler* const* handlers;
};

struct LocalAssignment {
    const char* name;
    const Statement* value;
};

struct PadState {
    U32 packet;
    U16 buttons;
    Byte leftTrigger;
    Byte rightTrigger;
    short leftX, leftY, rightX, rightY;
};
static_assert(sizeof(PadState) == 16);

struct JoyInfoEx {
    U32 dwSize, dwFlags, dwXpos, dwYpos, dwZpos, dwRpos, dwUpos, dwVpos;
    U32 dwButtons, dwButtonNumber, dwPOV, dwReserved1, dwReserved2;
};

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

struct ProfileEntry {
    U32 id;
    U32 hasStatFile;
    U32 lastSaveLow;
    U32 lastSaveHigh;
    char name[24];
};
static_assert(sizeof(ProfileEntry) == 40);

struct ProfileDatabase {
    U32 magic;
    U32 version;
    U32 count;
    U32 nextId;
    U32 activeId;
    U32 checksum;
    ProfileEntry entries[MAX_PROFILES];
};

using Module = void*;
using GetPadState = U32 (__attribute__((stdcall)) *)(U32, PadState*);
using GetKeyState = short (__attribute__((stdcall)) *)(int);
using GetWindowProcess = U32 (__attribute__((stdcall)) *)(void*, U32*);
using JoyGetPosExFn = U32 (__attribute__((stdcall)) *)(U32, JoyInfoEx*);
using JoyGetDevCapsAFn = U32 (__attribute__((stdcall)) *)(U32, JoyCapsA*, U32);

struct GuestDisplay {
    Byte* menu;
    Byte** waitingItems;
    Byte** joinedItems;
    U32 waitingCount;
    U32 joinedCount;
    Token* hostActionLabel;
    Token* guestStatus;
};

struct ProfileDisplay {
    Token* statusLabel;
    Token* useLabel;
    Token* switchLabel;
    Token* createLabel;
    Token* deleteLabel;
};

struct MenuStorage {
    U32 status;            // +0
    U32 opens;             // +4
    const Byte* activeMenu;// +8
    Byte* arenaEnd;        // +12
    U32 profileOpens;      // +16
    U32 joinOpens;         // +20
    U32 lobbyOpens;        // +24
    U32 nativeSaveCount;   // +28
    U32 padPolls;          // +32
    U32 connectedMask;     // +36
    U32 joinedPad;         // +40 (1..4=XInput, 5=Keyboard, 6..9=PlayStation/DirectInput, 0=none)
    U32 lastPoll;          // +44
    U32 pressedMask;       // +48
    U32 sampledMask;       // +52
    U32 xinputChecked;     // +56
    GetPadState getPadState;// +60
    U32 splitSessionActive;// +64 (1 ONLY when user explicitly chose Split Screen!)
    Byte* profile;
    Byte* join;
    Byte* lobby;
    const HandlerSet* continueToLobby;
    Byte* joinContinue;
    GuestDisplay joinGuest;
    GuestDisplay lobbyGuest;
    Byte* lobbyContinue;
    const HandlerSet* chooseOperation;
    Byte* modes;
    Byte* survival;
    Byte* missions;
    Byte* survivalSetup;
    Byte* missionSetup;
    // Sentinel menus for instant C++ profile & mode callbacks
    Byte* actProfUse;
    Byte* actProfNext;
    Byte* actProfNew;
    Byte* actProfDel;
    Byte* actModeSolo;
    ProfileDisplay profDisp;
    ProfileDatabase profDb;
    U32 selectedIdx;
    U32 deleteConfirmArmed;
    U32 lastMirrorTick;
    U32 lastNativeWriteLow;
    U32 lastNativeWriteHigh;
    bool returningFromJoin;
    bool profilePending;
    bool profLoaded;
    U32 backPressedMask;
    GetKeyState getKeyState;
    GetWindowProcess getWindowProcess;
    JoyGetPosExFn joyGetPosEx;
    JoyGetDevCapsAFn joyGetDevCapsA;
    U32 joyIsSonyMask;
    U32 joyIsXInputMask;
    U32 keyStateMask;
    char lblUseBuf[64];
    char lblSwitchBuf[64];
    char lblDeleteBuf[64];
    char lblStatusBuf[80];
    U32 lastFocusPoll;     // unused placeholder for alignment
    U32 reservedPadMenu[4];
    const Byte* items[originalCount + itemsPerRow];
    alignas(4) Byte arena[0x3E800];
};
static_assert(__builtin_offsetof(MenuStorage, joinedPad) == 40);
static_assert(__builtin_offsetof(MenuStorage, splitSessionActive) == 64);
static_assert(sizeof(MenuStorage) <= 0x40200);

constexpr char newButtonName[] = "SPECOPS_BUTTON_LIST_SPLIT";
constexpr char soloButtonName[] = "SPECOPS_BUTTON_LIST_2";
constexpr char newLabel[] = "PANTALLA DIVIDIDA";
constexpr char currentRow[] = "ui_buttonNavGroupCurrent";
constexpr char selection[] = "ui_swf_selection";
constexpr char actionScript[] =
    "\"play\" \"mouse_click\" ; "
    "\"setdvar\" \"solo_play\" 0 ; "
    "\"setdvar\" \"ui_online_coop\" 0 ; "
    "\"close\" \"main_specops\" ; \"close\" \"main_selection\" ; "
    "\"open\" \"mw3_so_join\" ; ";
constexpr char closeSelf[] = "\"close\" \"self\" ; ";
constexpr char openTextPanel[] =
    "\"play\" \"tabs_slide\" ; \"lerp\" x \"from\" - \"460\" \"to\" 0 \"over\" \"0.05\" ; "
    "\"focusfirst\" ; ";
constexpr char cancelProfile[] =
    "\"close\" \"self\" ; \"close\" \"main_specops\" ; "
    "\"setGameMode\" \"none\" ; \"setdvar\" \"requirestats\" 0 ; \"open\" \"main_selection\" ; ";
constexpr char openLobby[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_join\" ; \"open\" \"mw3_so_lobby\" ; ";
constexpr char openModes[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_lobby\" ; \"open\" \"mw3_so_modes\" ; ";
constexpr char openSurvival[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_modes\" ; \"open\" \"mw3_so_survival\" ; ";
constexpr char openMissions[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_modes\" ; \"open\" \"mw3_so_missions\" ; ";
constexpr char returnToJoin[] = "\"close\" \"self\" ; \"open\" \"mw3_so_join\" ; ";
constexpr char returnToLobby[] = "\"close\" \"self\" ; \"open\" \"mw3_so_lobby\" ; ";
constexpr char returnToModes[] = "\"close\" \"self\" ; \"open\" \"mw3_so_modes\" ; ";
constexpr char returnToSurvival[] = "\"close\" \"self\" ; \"open\" \"mw3_so_survival\" ; ";
constexpr char returnToMissions[] = "\"close\" \"self\" ; \"open\" \"mw3_so_missions\" ; ";
constexpr char openDifficultyP1[] = "\"play\" \"mouse_click\" ; \"open\" \"popmenu_specialops_splitscreen_difficulty_p1\" ; ";
constexpr char openDifficultyP2[] = "\"play\" \"mouse_click\" ; \"open\" \"popmenu_specialops_splitscreen_difficulty_p2\" ; ";
constexpr char launchSurvival[] =
    "\"play\" \"mouse_click\" ; "
    "\"setdvar\" \"solo_play\" 0 ; \"setdvar\" \"ui_online_coop\" 0 ; "
    "\"setdvar\" \"specialops\" 1 ; \"setdvar\" \"so_survival\" 1 ; "
    "\"close\" \"self\" ; \"exec\" \"devmap dvarstring(ui_load_so_level)\" ; ";
constexpr char actUseScript[] = "\"play\" \"mouse_click\" ; \"open\" \"mw3_so_prof_use\" ; ";
constexpr char actNextScript[] = "\"play\" \"mouse_click\" ; \"open\" \"mw3_so_prof_next\" ; ";
constexpr char actNewScript[] = "\"play\" \"mouse_click\" ; \"open\" \"mw3_so_prof_new\" ; ";
constexpr char actDelScript[] = "\"play\" \"mouse_click\" ; \"open\" \"mw3_so_prof_del\" ; ";
constexpr char actSoloSentinel[] = "\"setdvar\" \"solo_play\" 1 ; \"open\" \"mw3_so_mode_solo\" ; ";

constexpr const char* profileBtnNames[5] = {
    "mw3_so_prof_btn_0", "mw3_so_prof_btn_1", "mw3_so_prof_btn_2",
    "mw3_so_prof_btn_3", "mw3_so_prof_btn_4"
};

constexpr U32 keyboardSeat = 5;
constexpr char returnFromJoin[] = "\"close\" \"self\" ; \"open\" \"main_specops\" ; ";
constexpr char waitingPad[] = "CONECTA MANDO (XBOX/PS) O PULSA TAB";
constexpr char pressToJoin[] = "PULSA A/X/START (MANDO) O TAB (TECLADO)";
constexpr char keyboardCardLabel[] = "TECLADO / SESION LOCAL";
constexpr char joinedCardLabels[8][30] = {
    "MANDO XBOX 1 / LOCAL", "MANDO XBOX 2 / LOCAL",
    "MANDO XBOX 3 / LOCAL", "MANDO XBOX 4 / LOCAL",
    "MANDO PS/USB 1 / LOCAL", "MANDO PS/USB 2 / LOCAL",
    "MANDO PS/USB 3 / LOCAL", "MANDO PS/USB 4 / LOCAL",
};

template<class T> T& field(Byte* address, U32 offset) { return *reinterpret_cast<T*>(address + offset); }
template<class T> const T& field(const Byte* address, U32 offset) { return *reinterpret_cast<const T*>(address + offset); }
template<class T> T api(U32 address) { return *reinterpret_cast<T*>(address); }

bool textEquals(const char* value, const char* expected) {
    if (!value) return false;
    while (*expected) { if (*value++ != *expected++) return false; }
    return *value == 0;
}

bool startsWith(const char* value, const char* prefix) {
    if (!value) return false;
    while (*prefix) { if (*value++ != *prefix++) return false; }
    return true;
}

bool containsICase(const char* hay, const char* needle) {
    if (!hay || !needle) return false;
    for (U32 i = 0; hay[i]; ++i) {
        U32 j = 0;
        while (needle[j]) {
            char a = hay[i + j], b = needle[j];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + 32);
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + 32);
            if (a != b) break;
            ++j;
        }
        if (!needle[j]) return true;
    }
    return false;
}

void copyBytes(Byte* target, const Byte* source, U32 size) {
    for (U32 i = 0; i < size; ++i) target[i] = source[i];
}

void zeroBytes(Byte* target, U32 size) {
    for (U32 i = 0; i < size; ++i) target[i] = 0;
}

char* appendText(char* dst, const char* src) {
    while (src && *src) *dst++ = *src++;
    *dst = 0;
    return dst;
}

char* appendUint(char* dst, U32 v) {
    char tmp[16];
    U32 n = 0;
    do { tmp[n++] = static_cast<char>('0' + (v % 10u)); v /= 10u; } while (v);
    while (n) *dst++ = tmp[--n];
    *dst = 0;
    return dst;
}

char* appendHex64(char* dst, U32 high, U32 low) {
    static const char hex[] = "0123456789abcdef";
    bool started = false;
    for (int i = 7; i >= 0; --i) {
        U32 d = (high >> (i * 4)) & 0xFu;
        if (d || started) { *dst++ = hex[d]; started = true; }
    }
    for (int i = 7; i >= 0; --i) {
        U32 d = (low >> (i * 4)) & 0xFu;
        if (d || started || i == 0) { *dst++ = hex[d]; started = true; }
    }
    *dst = 0;
    return dst;
}

// ============================================================================
// Safe, Atomic Persistent Profile Manager (players2\mw3ss_profiles\)
// ============================================================================
U32 fnv1a(const Byte* data, U32 len) {
    U32 h = 2166136261u;
    for (U32 i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

U32 computeDbChecksum(const ProfileDatabase& db) {
    ProfileDatabase copy = db;
    copy.checksum = 0;
    return fnv1a(reinterpret_cast<const Byte*>(&copy), sizeof(copy));
}

bool readFileExact(const char* path, Byte* buf, U32 maxBytes, U32& outRead) {
    using CreateFileAFn = void* (__attribute__((stdcall)) *)(const char*, U32, U32, void*, U32, U32, void*);
    using ReadFileFn = int (__attribute__((stdcall)) *)(void*, void*, U32, U32*, void*);
    using CloseHandleFn = int (__attribute__((stdcall)) *)(void*);
    outRead = 0;
    void* h = api<CreateFileAFn>(0x7E21D0)(path, 0x80000000u, 1u, nullptr, 3u, 0x80u, nullptr);
    if (reinterpret_cast<U32>(h) == 0xFFFFFFFFu || !h) return false;
    U32 rd = 0;
    const bool ok = api<ReadFileFn>(0x7E2308)(h, buf, maxBytes, &rd, nullptr) != 0;
    api<CloseHandleFn>(0x7E21F4)(h);
    outRead = rd;
    return ok && rd > 0;
}

bool writeFileAtomic(const char* path, const Byte* data, U32 len) {
    using CreateFileAFn = void* (__attribute__((stdcall)) *)(const char*, U32, U32, void*, U32, U32, void*);
    using WriteFileFn = int (__attribute__((stdcall)) *)(void*, const void*, U32, U32*, void*);
    using FlushFn = int (__attribute__((stdcall)) *)(void*);
    using CloseHandleFn = int (__attribute__((stdcall)) *)(void*);
    using DeleteFileAFn = int (__attribute__((stdcall)) *)(const char*);
    using MoveFileAFn = int (__attribute__((stdcall)) *)(const char*, const char*);

    char tmp[160];
    char* p = appendText(tmp, path);
    appendText(p, ".tmp");

    void* h = api<CreateFileAFn>(0x7E21D0)(tmp, 0x40000000u, 0u, nullptr, 2u, 0x80u, nullptr);
    if (reinterpret_cast<U32>(h) == 0xFFFFFFFFu || !h) return false;
    U32 wr = 0;
    const bool wok = api<WriteFileFn>(0x7E2228)(h, data, len, &wr, nullptr) != 0 && wr == len;
    api<FlushFn>(0x7E20A8)(h);
    api<CloseHandleFn>(0x7E21F4)(h);
    if (!wok) {
        api<DeleteFileAFn>(0x7E230C)(tmp);
        return false;
    }
    api<DeleteFileAFn>(0x7E230C)(path);
    return api<MoveFileAFn>(0x7E2130)(tmp, path) != 0;
}

bool copyFileAtomic(const char* src, const char* dst) {
    Byte buf[0x4000];
    U32 got = 0;
    if (!readFileExact(src, buf, sizeof(buf), got)) return false;
    return writeFileAtomic(dst, buf, got);
}

void ensureProfileDirs() {
    using CreateDirAFn = int (__attribute__((stdcall)) *)(const char*, void*);
    api<CreateDirAFn>(0x7E2120)("players2", nullptr);
    api<CreateDirAFn>(0x7E2120)("players2\\mw3ss_profiles", nullptr);
}

void getCurrentXuid(U32& high, U32& low) {
    const auto* account = *reinterpret_cast<const Byte* const*>(0x1EFC584);
    low = account ? field<U32>(account, 0x112) : 0u;
    high = account ? field<U32>(account, 0x116) : 0u;
}

void buildNativeStatPath(char* out, const char* prefix, U32 high, U32 low) {
    char* p = appendText(out, "players2\\");
    p = appendText(p, prefix);
    *p++ = '_';
    p = appendHex64(p, high, low);
    appendText(p, ".stat");
}

void buildProfileFilePath(char* out, U32 id, const char* suffix) {
    char* p = appendText(out, "players2\\mw3ss_profiles\\prof_");
    p = appendUint(p, id);
    appendText(p, suffix);
}

struct NativeStatPaths {
    char main[128], mainBak[128];
    char s00[128], s00Bak[128];
    char s05[128], s05Bak[128];
};

void getAllNativeStatPaths(NativeStatPaths& paths) {
    U32 high = 0u, low = 0u;
    getCurrentXuid(high, low);
    buildNativeStatPath(paths.main, "iw5_md202ef8d", high, low);
    buildNativeStatPath(paths.mainBak, "iw5_md202ef8d.bak", high, low);
    buildNativeStatPath(paths.s00, "iw5_md202ef8d_0_0", high, low);
    buildNativeStatPath(paths.s00Bak, "iw5_md202ef8d_0_0.bak", high, low);
    buildNativeStatPath(paths.s05, "iw5_md202ef8d_0_5", high, low);
    buildNativeStatPath(paths.s05Bak, "iw5_md202ef8d_0_5.bak", high, low);
}

// Flush live in-memory player stats into native encrypted .stat + .bak files immediately
void flushEngineStatsToDisk() {
    auto* loaded = reinterpret_cast<Byte*>(0x17668B1);
    auto* dirty1 = reinterpret_cast<Byte*>(0x17668B3);
    auto* dirty2 = reinterpret_cast<Byte*>(0x17668B5);
    auto* busy   = reinterpret_cast<Byte*>(0x17668B6);
    if (*loaded && !*busy) {
        *dirty1 = 1u;
        *dirty2 = 1u;
        using SaveStatsFn = void (__cdecl *)(int);
        reinterpret_cast<SaveStatsFn>(0x484990)(0);
    }
}

// Force IW5's in-memory LiveStorage buffer to load the newly selected profile (or reset groups 0 & 1 cleanly)
void reloadEngineStatsFromDisk(bool freshProfile) {
    if (freshProfile) {
        using ResetStatsFn = void (__cdecl *)(int, int);
        reinterpret_cast<ResetStatsFn>(0x49F900)(0, 0);
        reinterpret_cast<ResetStatsFn>(0x49F900)(0, 1);
        flushEngineStatsToDisk();
    } else {
        using ReadStatsFn = void (__cdecl *)(int);
        reinterpret_cast<ReadStatsFn>(0x4E7BB0)(0);
    }
}

bool getFileWriteTime(const char* path, U32& low, U32& high) {
    using FindFirst = void* (__attribute__((stdcall)) *)(const char*, void*);
    using FindClose = int (__attribute__((stdcall)) *)(void*);
    alignas(4) Byte rec[320];
    void* h = api<FindFirst>(0x7E2194)(path, rec);
    if (reinterpret_cast<U32>(h) == 0xFFFFFFFFu) return false;
    low = field<U32>(rec, 20);
    high = field<U32>(rec, 24);
    api<FindClose>(0x7E2320)(h);
    return true;
}

void saveProfileDb(MenuStorage& storage) {
    ensureProfileDirs();
    storage.profDb.magic = PROFILE_DB_MAGIC;
    storage.profDb.version = 1;
    storage.profDb.checksum = computeDbChecksum(storage.profDb);
    writeFileAtomic("players2\\mw3ss_profiles\\profiles.dat",
                    reinterpret_cast<const Byte*>(&storage.profDb), sizeof(storage.profDb));
    writeFileAtomic("players2\\mw3ss_profiles\\profiles.dat.bak",
                    reinterpret_cast<const Byte*>(&storage.profDb), sizeof(storage.profDb));
}

void snapshotActiveToProfile(MenuStorage& storage, U32 profId, bool flushLive = true) {
    if (!profId) return;
    if (flushLive && profId == storage.profDb.activeId) {
        flushEngineStatsToDisk();
    }
    NativeStatPaths nat{};
    getAllNativeStatPaths(nat);
    char pMain[128], pBak[128], p00[128], p05[128];
    buildProfileFilePath(pMain, profId, ".stat");
    buildProfileFilePath(pBak, profId, ".stat.bak");
    buildProfileFilePath(p00, profId, "_0_0.stat");
    buildProfileFilePath(p05, profId, "_0_5.stat");
    ensureProfileDirs();
    // Preserve previous profile snapshot as .bak before replacing
    copyFileAtomic(pMain, pBak);
    const bool okMain = copyFileAtomic(nat.main, pMain);
    const bool ok00 = copyFileAtomic(nat.s00, p00);
    const bool ok05 = copyFileAtomic(nat.s05, p05);
    if (okMain || ok00 || ok05) {
        U32 tl = 0, th = 0;
        if (!getFileWriteTime(nat.main, tl, th)) getFileWriteTime(nat.s00, tl, th);
        storage.lastNativeWriteLow = tl;
        storage.lastNativeWriteHigh = th;
        for (U32 i = 0; i < storage.profDb.count; ++i) {
            if (storage.profDb.entries[i].id == profId) {
                storage.profDb.entries[i].hasStatFile = 1;
                storage.profDb.entries[i].lastSaveLow = tl;
                storage.profDb.entries[i].lastSaveHigh = th;
                break;
            }
        }
        saveProfileDb(storage);
    }
}

void loadProfileDb(MenuStorage& storage) {
    if (storage.profLoaded) return;
    storage.profLoaded = true;
    ensureProfileDirs();

    U32 got = 0;
    bool loaded = readFileExact("players2\\mw3ss_profiles\\profiles.dat",
                                reinterpret_cast<Byte*>(&storage.profDb), sizeof(storage.profDb), got);
    if (!loaded || got != sizeof(storage.profDb) || storage.profDb.magic != PROFILE_DB_MAGIC ||
        storage.profDb.checksum != computeDbChecksum(storage.profDb) ||
        storage.profDb.count == 0 || storage.profDb.count > MAX_PROFILES) {
        // Fallback to backup manifest if primary was ever interrupted
        loaded = readFileExact("players2\\mw3ss_profiles\\profiles.dat.bak",
                               reinterpret_cast<Byte*>(&storage.profDb), sizeof(storage.profDb), got);
        if (!loaded || got != sizeof(storage.profDb) || storage.profDb.magic != PROFILE_DB_MAGIC ||
            storage.profDb.checksum != computeDbChecksum(storage.profDb) ||
            storage.profDb.count == 0 || storage.profDb.count > MAX_PROFILES) {
            zeroBytes(reinterpret_cast<Byte*>(&storage.profDb), sizeof(storage.profDb));
            storage.profDb.magic = PROFILE_DB_MAGIC;
            storage.profDb.version = 1;
            storage.profDb.count = 1;
            storage.profDb.nextId = 2;
            storage.profDb.activeId = 1;
            storage.profDb.entries[0].id = 1;
            appendText(storage.profDb.entries[0].name, "PERFIL 1");
            snapshotActiveToProfile(storage, 1);
            saveProfileDb(storage);
        }
    }

    storage.selectedIdx = 0;
    for (U32 i = 0; i < storage.profDb.count; ++i) {
        if (storage.profDb.entries[i].id == storage.profDb.activeId) {
            storage.selectedIdx = i;
            break;
        }
    }
    NativeStatPaths nat{};
    getAllNativeStatPaths(nat);
    if (!getFileWriteTime(nat.main, storage.lastNativeWriteLow, storage.lastNativeWriteHigh)) {
        getFileWriteTime(nat.s00, storage.lastNativeWriteLow, storage.lastNativeWriteHigh);
    }
}

void syncActiveProfileMirror(MenuStorage& storage) {
    if (!storage.profLoaded || !storage.profDb.activeId) return;
    NativeStatPaths nat{};
    getAllNativeStatPaths(nat);
    U32 tl = 0, th = 0;
    if (!getFileWriteTime(nat.main, tl, th) && !getFileWriteTime(nat.s00, tl, th)) return;
    if (tl != storage.lastNativeWriteLow || th != storage.lastNativeWriteHigh) {
        snapshotActiveToProfile(storage, storage.profDb.activeId, false);
    }
}

void refreshProfileLabels(MenuStorage& storage) {
    if (!storage.profDisp.useLabel) return;
    loadProfileDb(storage);
    if (storage.selectedIdx >= storage.profDb.count) storage.selectedIdx = 0;
    const ProfileEntry& cur = storage.profDb.entries[storage.selectedIdx];

    char* p = appendText(storage.lblStatusBuf, "ACTIVO: ");
    p = appendText(p, cur.name);
    p = appendText(p, cur.hasStatFile ? "  [GUARDADO SEGURO]" : "  [PERFIL NUEVO]");

    p = appendText(storage.lblUseBuf, "USAR PERFIL: ");
    appendText(p, cur.name);

    p = appendText(storage.lblSwitchBuf, "CAMBIAR PERFIL (");
    p = appendUint(p, storage.selectedIdx + 1u);
    p = appendText(p, " / ");
    p = appendUint(p, storage.profDb.count);
    appendText(p, ")");

    if (storage.deleteConfirmArmed) {
        p = appendText(storage.lblDeleteBuf, "CONFIRMAR ELIMINAR: ");
        appendText(p, cur.name);
    } else {
        appendText(storage.lblDeleteBuf, "ELIMINAR PERFIL SELECCIONADO");
    }

    storage.profDisp.statusLabel->data = reinterpret_cast<U32>(storage.lblStatusBuf);
    storage.profDisp.useLabel->data = reinterpret_cast<U32>(storage.lblUseBuf);
    storage.profDisp.switchLabel->data = reinterpret_cast<U32>(storage.lblSwitchBuf);
    storage.profDisp.deleteLabel->data = reinterpret_cast<U32>(storage.lblDeleteBuf);
}

void activateProfileStats(MenuStorage& storage, U32 targetId) {
    NativeStatPaths nat{};
    getAllNativeStatPaths(nat);
    char pMain[128], pBak[128], p00[128], p05[128];
    buildProfileFilePath(pMain, targetId, ".stat");
    buildProfileFilePath(pBak, targetId, ".stat.bak");
    buildProfileFilePath(p00, targetId, "_0_0.stat");
    buildProfileFilePath(p05, targetId, "_0_5.stat");
    using DeleteFileAFn = int (__attribute__((stdcall)) *)(const char*);
    const auto delFile = api<DeleteFileAFn>(0x7E230C);

    bool restored = false;
    if (copyFileAtomic(pMain, nat.main)) {
        copyFileAtomic(pMain, nat.mainBak);
        restored = true;
    } else if (copyFileAtomic(pBak, nat.main)) {
        copyFileAtomic(pBak, nat.mainBak);
        restored = true;
    } else {
        delFile(nat.main);
        delFile(nat.mainBak);
    }

    if (copyFileAtomic(p00, nat.s00)) {
        copyFileAtomic(p00, nat.s00Bak);
        restored = true;
    } else {
        delFile(nat.s00);
        delFile(nat.s00Bak);
    }

    if (copyFileAtomic(p05, nat.s05)) {
        copyFileAtomic(p05, nat.s05Bak);
        restored = true;
    } else {
        delFile(nat.s05);
        delFile(nat.s05Bak);
    }

    storage.profDb.activeId = targetId;
    reloadEngineStatsFromDisk(!restored);
    if (!restored) {
        snapshotActiveToProfile(storage, targetId, false);
    }
    if (!getFileWriteTime(nat.main, storage.lastNativeWriteLow, storage.lastNativeWriteHigh)) {
        getFileWriteTime(nat.s00, storage.lastNativeWriteLow, storage.lastNativeWriteHigh);
    }
}

void applySelectedProfile(MenuStorage& storage, const Byte* context) {
    loadProfileDb(storage);
    if (storage.selectedIdx >= storage.profDb.count) storage.selectedIdx = 0;
    const U32 targetId = storage.profDb.entries[storage.selectedIdx].id;
    const U32 prevId = storage.profDb.activeId;

    // 1. Flush & safely snapshot previous profile's progress before switching
    if (prevId && prevId != targetId) {
        snapshotActiveToProfile(storage, prevId, true);
    }

    // 2. Restore target profile into BOTH disk + live engine RAM (or reset cleanly for brand-new profile)
    activateProfileStats(storage, targetId);

    storage.deleteConfirmArmed = 0;
    saveProfileDb(storage);
    refreshProfileLabels(storage);

    // Close profile manager so user enters main_specops immediately with chosen profile live in memory!
    using NamedMenu = void (*)(const Byte*, const char*);
    reinterpret_cast<NamedMenu>(0x5262A0)(context, "mw3_so_profile");
}

void cycleNextProfile(MenuStorage& storage) {
    loadProfileDb(storage);
    storage.deleteConfirmArmed = 0;
    if (storage.profDb.count > 1) {
        storage.selectedIdx = (storage.selectedIdx + 1u) % storage.profDb.count;
    }
    refreshProfileLabels(storage);
}

void createNewProfile(MenuStorage& storage) {
    loadProfileDb(storage);
    storage.deleteConfirmArmed = 0;
    if (storage.profDb.count >= MAX_PROFILES) {
        refreshProfileLabels(storage);
        return;
    }
    const U32 idx = storage.profDb.count++;
    const U32 id = storage.profDb.nextId++;
    ProfileEntry& e = storage.profDb.entries[idx];
    zeroBytes(reinterpret_cast<Byte*>(&e), sizeof(e));
    e.id = id;
    e.hasStatFile = 0;
    char* p = appendText(e.name, "PERFIL ");
    appendUint(p, id);
    storage.selectedIdx = idx;
    saveProfileDb(storage);
    refreshProfileLabels(storage);
}

void deleteSelectedProfile(MenuStorage& storage) {
    loadProfileDb(storage);
    if (!storage.deleteConfirmArmed) {
        storage.deleteConfirmArmed = 1;
        refreshProfileLabels(storage);
        return;
    }
    storage.deleteConfirmArmed = 0;
    if (storage.selectedIdx >= storage.profDb.count) storage.selectedIdx = 0;
    const U32 delId = storage.profDb.entries[storage.selectedIdx].id;
    char pMain[128], pBak[128], p00[128], p05[128];
    buildProfileFilePath(pMain, delId, ".stat");
    buildProfileFilePath(pBak, delId, ".stat.bak");
    buildProfileFilePath(p00, delId, "_0_0.stat");
    buildProfileFilePath(p05, delId, "_0_5.stat");
    using DeleteFileAFn = int (__attribute__((stdcall)) *)(const char*);
    api<DeleteFileAFn>(0x7E230C)(pMain);
    api<DeleteFileAFn>(0x7E230C)(pBak);
    api<DeleteFileAFn>(0x7E230C)(p00);
    api<DeleteFileAFn>(0x7E230C)(p05);

    for (U32 i = storage.selectedIdx; i + 1u < storage.profDb.count; ++i) {
        storage.profDb.entries[i] = storage.profDb.entries[i + 1u];
    }
    if (storage.profDb.count > 0) --storage.profDb.count;
    if (storage.profDb.count == 0) {
        const U32 id = storage.profDb.nextId++;
        ProfileEntry& e = storage.profDb.entries[0];
        zeroBytes(reinterpret_cast<Byte*>(&e), sizeof(e));
        e.id = id;
        char* p = appendText(e.name, "PERFIL ");
        appendUint(p, id);
        storage.profDb.count = 1;
        storage.profDb.activeId = id;
    }
    if (storage.selectedIdx >= storage.profDb.count) storage.selectedIdx = 0;
    if (storage.profDb.activeId == delId) {
        const U32 nextActive = storage.profDb.entries[storage.selectedIdx].id;
        activateProfileStats(storage, nextActive);
    }
    saveProfileDb(storage);
    refreshProfileLabels(storage);
}

// ============================================================================
// Menu Arena & Cloning Helpers
// ============================================================================
template<class T>
T* reserve(MenuStorage& storage, U32 size = sizeof(T)) {
    const U32 alignedSize = (size + 3) & ~3u;
    if (alignedSize > static_cast<U32>(storage.arena + sizeof(storage.arena) - storage.arenaEnd)) {
        return nullptr;
    }
    auto* result = reinterpret_cast<T*>(storage.arenaEnd);
    storage.arenaEnd += alignedSize;
    return result;
}

Statement* copyStatement(MenuStorage& storage, const Statement* source) {
    if (!source || !source->tokens || !source->count || source->count > 64) return nullptr;
    auto* clone = reserve<Statement>(storage, statementSize);
    auto* tokens = reserve<Token>(storage, source->count * sizeof(Token));
    if (!clone || !tokens) return nullptr;
    copyBytes(reinterpret_cast<Byte*>(clone), reinterpret_cast<const Byte*>(source), statementSize);
    copyBytes(reinterpret_cast<Byte*>(tokens), reinterpret_cast<const Byte*>(source->tokens),
              source->count * sizeof(Token));
    clone->tokens = tokens;
    return clone;
}

bool moveDown(MenuStorage& storage, Byte* item, U32 oldRow) {
    const U32 count = field<U32>(item, itemFloatCount);
    const auto* source = field<const FloatExpression*>(item, itemFloats);
    if (!source || !count || count > 8) return false;
    auto* expressions = reserve<FloatExpression>(storage, count * sizeof(FloatExpression));
    if (!expressions) return false;
    U32 matches = 0;
    for (U32 i = 0; i < count; ++i) {
        expressions[i] = source[i];
        if (source[i].field != 1) continue;
        auto* y = copyStatement(storage, source[i].statement);
        if (!y || (y->count != 36 && y->count != 40)) return false;
        const U32 rowToken = y->count == 36 ? 24 : 26;
        auto* tokens = const_cast<Token*>(y->tokens);
        if (tokens[rowToken].kind != 1 || tokens[rowToken].type != 0 ||
                tokens[rowToken].data != oldRow || tokens[rowToken - 1].type != 2 ||
                tokens[rowToken - 2].data != 20) {
            return false;
        }
        tokens[rowToken].data = oldRow + 1;
        expressions[i].statement = y;
        ++matches;
    }
    if (matches != 1) return false;
    field<const FloatExpression*>(item, itemFloats) = expressions;
    field<float>(item, itemRectY) += 20.0f;
    field<float>(item, itemClientRectY) += 20.0f;
    return true;
}

bool updateFocus(MenuStorage& storage, Byte* item, U32 oldRow, bool splitButton = false) {
    const auto* original = field<const HandlerSet*>(item, itemFocus);
    if (!original || !original->handlers || original->count > 32) return false;
    auto* copy = reserve<HandlerSet>(storage);
    auto** pointers = reserve<const Handler*>(storage, original->count * sizeof(Handler*));
    if (!copy || !pointers) return false;
    bool hasRow = false, hasSelection = false;
    for (U32 i = 0; i < original->count; ++i) {
        const Handler* handler = original->handlers[i];
        pointers[i] = handler;
        if (!handler || (handler->type != 4 && handler->type != 6)) continue;
        const auto* assignment = static_cast<const LocalAssignment*>(handler->data);
        if (!assignment) continue;
        const bool isRow = handler->type == 4 && textEquals(assignment->name, currentRow);
        const bool isSelection = splitButton && handler->type == 6 && textEquals(assignment->name, selection);
        if (!isRow && !isSelection) continue;
        auto* value = copyStatement(storage, assignment->value);
        if (!value || value->count != 1 || value->tokens[0].kind != 1) return false;
        auto& token = *const_cast<Token*>(value->tokens);
        if (isRow) {
            if (token.type != 0 || token.data != oldRow) return false;
            token.data = oldRow + 1;
            hasRow = true;
        } else {
            if (token.type != 2 || !textEquals(reinterpret_cast<const char*>(token.data), soloButtonName)) {
                return false;
            }
            token.data = reinterpret_cast<U32>(newButtonName);
            hasSelection = true;
        }
        auto* replacement = reserve<LocalAssignment>(storage);
        auto* entry = reserve<Handler>(storage);
        if (!replacement || !entry) return false;
        *replacement = {assignment->name, value};
        *entry = {replacement, handler->type};
        pointers[i] = entry;
    }
    if (!hasRow || (splitButton && !hasSelection)) return false;
    *copy = {original->count, pointers};
    field<const HandlerSet*>(item, itemFocus) = copy;
    return true;
}

bool bindSplitIcon(MenuStorage& storage, Byte* item) {
    auto* expression = copyStatement(storage, field<const Statement*>(item, itemVisibleExpression));
    if (!expression) return false;
    auto* tokens = const_cast<Token*>(expression->tokens);
    U32 matches = 0;
    for (U32 i = 0; i < expression->count; ++i) {
        if (tokens[i].kind == 1 && tokens[i].type == 2 &&
                textEquals(reinterpret_cast<const char*>(tokens[i].data), soloButtonName)) {
            tokens[i].data = reinterpret_cast<U32>(newButtonName);
            ++matches;
        }
    }
    if (matches != 1) return false;
    field<const Statement*>(item, itemVisibleExpression) = expression;
    return true;
}

const HandlerSet* appendScript(MenuStorage& storage, const char* script,
                               const HandlerSet* previous = nullptr) {
    const U32 count = previous ? previous->count : 0;
    if (count > 32 || (count && !previous->handlers)) return nullptr;
    auto* action = reserve<Handler>(storage);
    auto** handlers = reserve<const Handler*>(storage, (count + 1) * sizeof(Handler*));
    auto* set = reserve<HandlerSet>(storage);
    if (!action || !handlers || !set) return nullptr;
    for (U32 i = 0; i < count; ++i) handlers[i] = previous->handlers[i];
    *action = {script, 0};
    handlers[count] = action;
    *set = {count + 1, handlers};
    return set;
}

const HandlerSet* prependScript(MenuStorage& storage, const char* script, const HandlerSet* original) {
    const U32 count = original ? original->count : 0;
    if (count > 32 || (count && !original->handlers)) return nullptr;
    auto* action = reserve<Handler>(storage);
    auto** handlers = reserve<const Handler*>(storage, (count + 1) * sizeof(Handler*));
    auto* set = reserve<HandlerSet>(storage);
    if (!action || !handlers || !set) return nullptr;
    *action = {script, 0};
    handlers[0] = action;
    for (U32 i = 0; i < count; ++i) handlers[i + 1] = original->handlers[i];
    *set = {count + 1, handlers};
    return set;
}

Token* setLabel(MenuStorage& storage, Byte* item, const char* value, U32 expressionOffset = itemTextExpression) {
    auto* label = copyStatement(storage, field<const Statement*>(item, expressionOffset));
    if (!label || label->count != 2 || label->tokens[1].kind != 1 || label->tokens[1].type != 2) {
        return nullptr;
    }
    auto* token = const_cast<Token*>(label->tokens) + 1;
    token->data = reinterpret_cast<U32>(value);
    field<const Statement*>(item, expressionOffset) = label;
    return token;
}

void placeItem(Byte* item, const Rect& rect) {
    field<Rect>(item, 4) = rect;
    field<Rect>(item, 0x18) = rect;
    field<U32>(item, itemFloatCount) = 0;
    field<const Statement*>(item, itemVisibleExpression) = nullptr;
}

Byte* placeVisual(MenuStorage& storage, Byte* menu, const Byte* source, const Rect& rect) {
    auto* item = reserve<Byte>(storage, itemSize);
    if (!item) return nullptr;
    copyBytes(item, source, itemSize);
    placeItem(item, rect);
    field<Byte*>(item, itemParent) = menu;
    field<U32>(item, 0x48) |= 4;
    return item;
}

Byte* signInRule(MenuStorage& storage, Byte* menu, const Byte* source, const Rect& rect, float opacity) {
    auto* item = placeVisual(storage, menu, source, rect);
    if (!item) return nullptr;
    field<float>(item, 0x50) = 0.70f;
    field<float>(item, 0x54) = 0.76f;
    field<float>(item, 0x58) = 0.71f;
    field<float>(item, 0x5C) = opacity;
    return item;
}

Byte* signInLabel(MenuStorage& storage, Byte* menu, const Byte* source, const Rect& rect,
                  const char* label, float scale) {
    auto* item = placeVisual(storage, menu, source, rect);
    if (!item) return nullptr;
    field<float>(item, 0xD4) = scale;
    return setLabel(storage, item, label) ? item : nullptr;
}

// Create an invisible 0-frame self-closing sentinel menu that invokes a C++ callback on open
Byte* createSentinelMenu(MenuStorage& storage, const Byte* source, const char* name) {
    auto* menu = reserve<Byte>(storage, menuSize);
    auto* data = reserve<Byte>(storage, menuDataSize);
    if (!menu || !data || !source) return nullptr;
    copyBytes(menu, source, menuSize);
    copyBytes(data, field<const Byte*>(source, 0), menuDataSize);
    field<const char*>(menu, 4) = name;
    field<Byte*>(menu, 0) = data;
    field<U32>(menu, menuItemCount) = 0;
    field<Byte**>(menu, menuItems) = nullptr;
    field<Rect>(menu, 8) = {0, 0, 0, 0, 0, 0};
    field<const HandlerSet*>(data, menuOnOpen) = appendScript(storage, closeSelf);
    field<const HandlerSet*>(data, menuOnClose) = nullptr;
    field<const HandlerSet*>(data, menuOnEscape) = nullptr;
    field<const HandlerSet*>(data, menuOnRequestClose) = nullptr;
    field<const void*>(data, menuKeyHandlers) = nullptr;
    return menu;
}

Byte* cloneModePanel(MenuStorage& storage, const Byte* source,
                     const HandlerSet* firstAction, const HandlerSet* secondAction,
                     const HandlerSet* escape, const Byte* const* rootItems) {
    if (!source || field<U32>(source, menuItemCount) != 24) return nullptr;
    const auto* sourceData = field<const Byte*>(source, 0);
    const auto* sourceItems = field<const Byte* const*>(source, menuItems);
    if (!sourceData || !sourceItems || !sourceItems[5] || !sourceItems[7]) return nullptr;
    const char* firstName = field<const char*>(sourceItems[5], 0);
    const char* secondName = field<const char*>(sourceItems[7], 0);
    if ((!textEquals(firstName, "Survival") && !textEquals(firstName, "Supervivencia")) ||
            (!textEquals(secondName, "Mision") && !textEquals(secondName, "Mission"))) return nullptr;
    auto* menu = reserve<Byte>(storage, menuSize);
    auto* data = reserve<Byte>(storage, menuDataSize);
    auto** items = reserve<Byte*>(storage, 28 * sizeof(Byte*));
    if (!menu || !data || !items || !firstAction || !secondAction || !escape) return nullptr;
    copyBytes(menu, source, menuSize);
    copyBytes(data, sourceData, menuDataSize);
    field<const char*>(menu, 4) = "mw3_so_modes";
    field<Byte*>(menu, 0) = data;
    field<Byte**>(menu, menuItems) = items;
    field<U32>(data, 0) = 1;
    field<const HandlerSet*>(data, menuOnEscape) = escape;
    U32 count = 0;
    for (U32 i = 0; i < 4; ++i) {
        auto* background = reserve<Byte>(storage, itemSize);
        if (!background) return nullptr;
        copyBytes(background, rootItems[i], itemSize);
        field<Byte*>(background, itemParent) = menu;
        items[count++] = background;
    }
    for (U32 i = 0; i < 24; ++i) {
        if (i == 9 || i == 10 || i == 19 || i == 22) continue;
        if (!sourceItems[i]) return nullptr;
        auto* item = reserve<Byte>(storage, itemSize);
        if (!item) return nullptr;
        copyBytes(item, sourceItems[i], itemSize);
        field<Byte*>(item, itemParent) = menu;
        if (i == 5) field<const HandlerSet*>(item, itemAction) = firstAction;
        if (i == 7) field<const HandlerSet*>(item, itemAction) = secondAction;
        items[count++] = item;
    }
    field<U32>(menu, menuItemCount) = count;
    return menu;
}

Byte* cloneTextPanel(MenuStorage& storage, const Byte* source, const char* name,
                     const char* heading, const char* first, const char* second,
                     const HandlerSet* firstAction, const HandlerSet* secondAction,
                     const HandlerSet* escape) {
    if (!source || field<U32>(source, menuItemCount) != 23 || !escape) return nullptr;
    const auto* sourceData = field<const Byte*>(source, 0);
    const auto* sourceItems = field<const Byte* const*>(source, menuItems);
    if (!sourceData || !sourceItems || !sourceItems[textPanelFirstButton] ||
            !textEquals(field<const char*>(sourceItems[textPanelFirstButton], 0),
                        "popmenu_specialops_difficulty_0")) return nullptr;
    auto* menu = reserve<Byte>(storage, menuSize);
    auto* data = reserve<Byte>(storage, menuDataSize);
    auto** items = reserve<Byte*>(storage, 26 * sizeof(Byte*));
    if (!menu || !data || !items) return nullptr;
    copyBytes(menu, source, menuSize);
    copyBytes(data, sourceData, menuDataSize);
    field<const char*>(menu, 4) = name;
    field<Byte*>(menu, 0) = data;
    field<Byte**>(menu, menuItems) = items;
    const auto* sourceOpen = field<const HandlerSet*>(sourceData, menuOnOpen);
    if (!sourceOpen || sourceOpen->count > 32 || !sourceOpen->handlers) return nullptr;
    auto** layout = reserve<const Handler*>(storage, sourceOpen->count * sizeof(Handler*));
    if (!layout) return nullptr;
    U32 layoutCount = 0;
    for (U32 i = 0; i < sourceOpen->count; ++i) {
        const auto* handler = sourceOpen->handlers[i];
        if (handler && handler->type >= 3 && handler->type <= 6) layout[layoutCount++] = handler;
    }
    const HandlerSet layoutHandlers{layoutCount, layout};
    const auto* safeOpen = appendScript(storage, openTextPanel, &layoutHandlers);
    if (!safeOpen) return nullptr;
    field<const HandlerSet*>(data, menuOnOpen) = safeOpen;
    field<const HandlerSet*>(data, menuOnRequestClose) = nullptr;
    field<const HandlerSet*>(data, menuOnEscape) = escape;
    field<const void*>(data, menuKeyHandlers) = nullptr;
    U32 count = 0;
    for (U32 i = 0; i < 14; ++i) {
        if (!sourceItems[i]) return nullptr;
        auto* item = reserve<Byte>(storage, itemSize);
        if (!item) return nullptr;
        copyBytes(item, sourceItems[i], itemSize);
        field<Byte*>(item, itemParent) = menu;
        if (i == textPanelHeading && !setLabel(storage, item, heading)) return nullptr;
        if (i == textPanelFirstButton) field<const HandlerSet*>(item, itemAction) = firstAction;
        if (i == textPanelFirstLabel && !setLabel(storage, item, first)) return nullptr;
        if (i == textPanelSecondButton) field<const HandlerSet*>(item, itemAction) = secondAction;
        if (i == 13 && !setLabel(storage, item, second)) return nullptr;
        items[count++] = item;
    }
    field<U32>(menu, menuItemCount) = count;
    return menu;
}

// Build full interactive 5-button Special Ops Profile Manager (Use / Switch / Create / Delete / Back)
Byte* buildProfileManager(MenuStorage& storage, const Byte* textSource,
                          const Byte* const* rootItems, const HandlerSet* cancelAction) {
    const auto* actUse = appendScript(storage, actUseScript);
    const auto* actNext = appendScript(storage, actNextScript);
    const auto* actNew = appendScript(storage, actNewScript);
    const auto* actDel = appendScript(storage, actDelScript);
    if (!actUse || !actNext || !actNew || !actDel || !cancelAction) return nullptr;

    auto* menu = cloneTextPanel(storage, textSource, "mw3_so_profile", "GESTOR DE PERFILES - SPECIAL OPS",
                                "USAR PERFIL", "CAMBIAR PERFIL", actUse, actNext, cancelAction);
    if (!menu) return nullptr;
    auto* data = field<Byte*>(menu, 0);
    auto** items = field<Byte**>(menu, menuItems);
    for (U32 i = 0; i < 4; ++i) {
        copyBytes(items[i], rootItems[i], itemSize);
        field<Byte*>(items[i], itemParent) = menu;
    }
    field<U32>(data, 0) = 1;
    field<Rect>(menu, 8) = {0, 0, 640, 480, 0, 0};
    field<U32>(menu, 0x48) &= ~0x07000000u;
    for (U32 offset = 0x4C; offset <= 0x58; offset += 4) {
        field<const Statement*>(data, offset) = nullptr;
    }

    auto* heading = items[textPanelHeading];
    auto* btnTpl = items[textPanelFirstButton];
    auto* lblTpl = items[textPanelFirstLabel];
    placeItem(heading, {-260, -155, 520, 28, 2, 2});
    field<U32>(heading, itemTextAlignment) = 9;

    // Status line showing selected profile & safe-save indicator
    auto* statusItem = signInLabel(storage, menu, lblTpl, {-250, -118, 500, 22, 2, 2}, "ACTIVO: PERFIL 1", 0.31f);
    if (!statusItem) return nullptr;
    field<U32>(statusItem, itemTextAlignment) = 9;
    items[4] = statusItem;

    // Ensure every profile button has its own unique name and updated itemFocus row/selection
    auto configureProfileBtn = [&](Byte* btn, U32 rowIdx) {
        const char* btnName = profileBtnNames[rowIdx];
        field<const char*>(btn, 0) = btnName;
        const auto* origFocus = field<const HandlerSet*>(btn, itemFocus);
        if (!origFocus || !origFocus->handlers || !origFocus->count || origFocus->count > 32) return;
        auto* copy = reserve<HandlerSet>(storage);
        auto** ptrs = reserve<const Handler*>(storage, origFocus->count * sizeof(Handler*));
        if (!copy || !ptrs) return;
        for (U32 i = 0; i < origFocus->count; ++i) {
            const Handler* h = origFocus->handlers[i];
            ptrs[i] = h;
            if (!h || (h->type != 4 && h->type != 6)) continue;
            const auto* assign = static_cast<const LocalAssignment*>(h->data);
            if (!assign || !assign->value || assign->value->count != 1) continue;
            const bool isRow = (h->type == 4 && textEquals(assign->name, currentRow));
            const bool isSel = (h->type == 6 && textEquals(assign->name, selection));
            if (!isRow && !isSel) continue;
            auto* val = copyStatement(storage, assign->value);
            if (!val) continue;
            auto& tok = *const_cast<Token*>(val->tokens);
            if (isRow && tok.kind == 1 && tok.type == 0) tok.data = rowIdx;
            else if (isSel && tok.kind == 1 && tok.type == 2) tok.data = reinterpret_cast<U32>(btnName);
            else continue;
            auto* repAssign = reserve<LocalAssignment>(storage);
            auto* repEntry = reserve<Handler>(storage);
            if (!repAssign || !repEntry) continue;
            *repAssign = {assign->name, val};
            *repEntry = {repAssign, h->type};
            ptrs[i] = repEntry;
        }
        *copy = {origFocus->count, ptrs};
        field<const HandlerSet*>(btn, itemFocus) = copy;
    };

    // 5 clean centered buttons: Use, Switch, Create, Delete, Back
    constexpr float bx = -160.0f, bw = 320.0f, bh = 26.0f;
    // Row 0: Use selected profile (items[10]/[11])
    placeItem(items[textPanelFirstButton], {bx, -75.0f, bw, bh, 2, 2});
    placeItem(items[textPanelFirstLabel], {bx, -75.0f, bw, bh, 2, 2});
    configureProfileBtn(items[textPanelFirstButton], 0u);
    field<U32>(items[textPanelFirstLabel], itemTextAlignment) = 9;
    field<float>(items[textPanelFirstLabel], 0xD4) = 0.32f;

    // Row 1: Switch profile (items[12]/[13])
    placeItem(items[textPanelSecondButton], {bx, -41.0f, bw, bh, 2, 2});
    placeItem(items[13], {bx, -41.0f, bw, bh, 2, 2});
    configureProfileBtn(items[textPanelSecondButton], 1u);
    field<U32>(items[13], itemTextAlignment) = 9;
    field<float>(items[13], 0xD4) = 0.31f;

    auto addRow = [&](U32& cnt, U32 rowIdx, float y, const char* text, const HandlerSet* act, Token*& outTok) -> bool {
        auto* btn = placeVisual(storage, menu, btnTpl, {bx, y, bw, bh, 2, 2});
        auto* lbl = placeVisual(storage, menu, lblTpl, {bx, y, bw, bh, 2, 2});
        if (!btn || !lbl) return false;
        configureProfileBtn(btn, rowIdx);
        field<const HandlerSet*>(btn, itemAction) = act;
        field<U32>(lbl, itemTextAlignment) = 9;
        field<float>(lbl, 0xD4) = 0.31f;
        outTok = setLabel(storage, lbl, text);
        if (!outTok) return false;
        items[cnt++] = btn;
        items[cnt++] = lbl;
        return true;
    };

    // Hide unused decorative indices 5..8 cleanly by placing them off-rect
    for (U32 k = 5; k <= 8; ++k) placeItem(items[k], {0, 0, 0, 0, 0, 0});

    U32 count = 14;
    Token* createTok = nullptr;
    Token* deleteTok = nullptr;
    Token* backTok = nullptr;
    if (!addRow(count, 2u, -7.0f, "CREAR NUEVO PERFIL", actNew, createTok)) return nullptr;
    if (!addRow(count, 3u, 27.0f, "ELIMINAR PERFIL SELECCIONADO", actDel, deleteTok)) return nullptr;
    if (!addRow(count, 4u, 69.0f, "VOLVER AL MENU PRINCIPAL", cancelAction, backTok)) return nullptr;

    auto* hint = signInLabel(storage, menu, lblTpl, {-250, 114.0f, 500, 20, 2, 2},
                             "CADA PERFIL CONSERVA SU PROGRESO E HISTORIAL DE FORMA AISLADA", 0.25f);
    if (!hint) return nullptr;
    field<U32>(hint, itemTextAlignment) = 9;
    items[count++] = hint;
    field<U32>(menu, menuItemCount) = count;

    storage.profDisp.statusLabel = const_cast<Token*>(field<const Statement*>(statusItem, itemTextExpression)->tokens) + 1;
    storage.profDisp.useLabel = const_cast<Token*>(field<const Statement*>(items[textPanelFirstLabel], itemTextExpression)->tokens) + 1;
    storage.profDisp.switchLabel = const_cast<Token*>(field<const Statement*>(items[13], itemTextExpression)->tokens) + 1;
    storage.profDisp.createLabel = createTok;
    storage.profDisp.deleteLabel = deleteTok;
    refreshProfileLabels(storage);
    return menu;
}

struct CardPart {
    U32 barracksItem;
    U32 localProfileItem;
    U32 expressionOffset;
    float x, y;
};

constexpr CardPart cardParts[] = {
    {103, 0, 0, 0.0f, 0.0f},
    {104, 0, 0, 1.33f, 1.33f},
    {105, 60, itemMaterialExpression, 2.53f, 2.57f},
    {106, 61, itemMaterialExpression, 33.9f, -4.1f},
    {110, 65, itemTextExpression, 33.9f, -4.1f},
    {111, 66, itemTextExpression, 40.0f, 21.5f},
    {117, 72, itemMaterialExpression, 192.0f, 18.9f},
    {118, 73, itemTextExpression, 212.0f, 19.17f},
};

bool appendProfileCard(MenuStorage& storage, Byte* menu, Byte** items, U32& count,
                       const Byte* const* barracks, const Byte* const* rootItems,
                       float left, float top, bool guest, const Byte* labelTemplate) {
    for (const auto& part : cardParts) {
        const auto* source = barracks[part.barracksItem];
        if (!source) return false;
        if (guest && (part.barracksItem == 110 || part.barracksItem >= 117)) continue;
        Rect rect = field<Rect>(source, 4);
        rect.x = left + part.x;
        rect.y = top + part.y;
        rect.horizontal = 2;
        rect.vertical = 2;
        auto* item = placeVisual(storage, menu, source, rect);
        if (!item) return false;

        if (guest && part.expressionOffset) {
            if (part.barracksItem == 111) {
                field<const Statement*>(item, itemTextExpression) =
                    field<const Statement*>(labelTemplate, itemTextExpression);
                if (!setLabel(storage, item, "JUGADOR 2 LOCAL")) return false;
            } else {
                constexpr U32 literalMaterialItem = 74;
                const bool emblem = part.barracksItem == 105;
                field<const Byte*>(item, itemMaterial) = nullptr;
                field<const Statement*>(item, itemMaterialExpression) =
                    field<const Statement*>(rootItems[literalMaterialItem], itemMaterialExpression);
                if (!setLabel(storage, item, emblem ? "cardicon_default" : "iw5_cardtitle_camo_classic",
                              itemMaterialExpression)) return false;
            }
        } else if (part.expressionOffset) {
            const auto* localItem = rootItems[part.localProfileItem];
            const auto* expression = field<const Statement*>(localItem, part.expressionOffset);
            if (!expression) return false;
            field<const Statement*>(item, part.expressionOffset) = expression;
            if (part.barracksItem == 106 || part.barracksItem == 110) {
                const U32 size = field<U32>(localItem, itemFloatCount);
                const auto* floats = field<const FloatExpression*>(localItem, itemFloats);
                if (size != 6 || !floats || floats[0].field != 0 || floats[1].field != 1) return false;
                field<U32>(item, itemFloatCount) = size - 2;
                field<const FloatExpression*>(item, itemFloats) = floats + 2;
            }
        }
        items[count++] = item;
    }
    return true;
}

GuestDisplay arrangeSignIn(MenuStorage& storage, Byte* menu, const Byte* const* rootItems,
                           const Byte* barracks, bool savedProfile, bool lobby) {
    if (!barracks || field<U32>(barracks, menuItemCount) != 139) return {};
    const auto* cardItems = field<const Byte* const*>(barracks, menuItems);
    if (!cardItems || !cardItems[18] || !cardItems[104]) return {};
    auto* data = field<Byte*>(menu, 0);
    auto** items = field<Byte**>(menu, menuItems);
    for (U32 i = 0; i < 4; ++i) {
        copyBytes(items[i], rootItems[i], itemSize);
        field<Byte*>(items[i], itemParent) = menu;
    }
    field<U32>(data, 0) = 1;
    field<Rect>(menu, 8) = {0, 0, 640, 480, 0, 0};
    field<U32>(menu, 0x48) &= ~0x07000000u;
    for (U32 offset = 0x4C; offset <= 0x58; offset += 4) {
        field<const Statement*>(data, offset) = nullptr;
    }

    auto* heading = items[textPanelHeading];
    auto* hostAction = items[textPanelFirstLabel];
    placeItem(heading, {-250, -184, 500, 27, 2, 2});
    field<U32>(heading, itemTextAlignment) = 9;
    if (!setLabel(storage, heading, lobby ? "SALA DE PANTALLA DIVIDIDA" : "REGISTRO DE PANTALLA DIVIDIDA")) return {};

    constexpr float cardLeft = -120.0f;
    constexpr float firstCardTop = -113.0f;
    constexpr float secondCardTop = 43.0f;
    constexpr U32 itemCapacity = 36;
    auto** waiting = reserve<Byte*>(storage, itemCapacity * sizeof(Byte*));
    auto** joined = reserve<Byte*>(storage, itemCapacity * sizeof(Byte*));
    if (!waiting || !joined) return {};
    for (U32 i = 0; i < 14; ++i) waiting[i] = items[i];
    items = waiting;
    items[4] = signInLabel(storage, menu, hostAction, {cardLeft, -135, 240, 17, 2, 2}, "JUGADOR 1", 0.29f);
    items[5] = signInLabel(storage, menu, hostAction, {cardLeft, -69, 240, 17, 2, 2},
                           savedProfile ? "PERFIL ACTIVO / TECLADO O MANDO" : "PERFIL PC / TECLADO O MANDO", 0.27f);
    items[6] = signInRule(storage, menu, cardItems[18], {-218, 0, 218, 0.55f, 2, 2}, 0.48f);
    items[7] = signInLabel(storage, menu, hostAction, {cardLeft, 91, 240, 18, 2, 2},
                           lobby ? "MANDO DESCONECTADO" : waitingPad, 0.27f);
    items[8] = signInRule(storage, menu, cardItems[18], {218, 0, -218, 0.55f, 2, 2}, 0.48f);
    if (!items[4] || !items[5] || !items[6] || !items[7] || !items[8]) return {};
    field<U32>(items[4], itemTextAlignment) = 9;
    field<U32>(items[5], itemTextAlignment) = 9;
    field<U32>(items[7], itemTextAlignment) = 9;

    placeItem(items[textPanelFirstButton], {cardLeft, -48, 240, 19, 2, 2});
    placeItem(hostAction, {cardLeft, -48, 240, 19, 2, 2});
    placeItem(items[textPanelSecondButton], {cardLeft, -27, 240, 18, 2, 2});
    placeItem(items[13], {cardLeft, -27, 240, 18, 2, 2});
    field<U32>(hostAction, itemTextAlignment) = 9;
    field<U32>(items[13], itemTextAlignment) = 9;
    field<float>(hostAction, 0xD4) = 0.31f;
    field<float>(items[13], 0xD4) = 0.29f;

    auto* titleLeft = signInRule(storage, menu, cardItems[18], {-156, -152, 156, 0.55f, 2, 2}, 0.46f);
    auto* titleRight = signInRule(storage, menu, cardItems[18], {156, -152, -156, 0.55f, 2, 2}, 0.46f);
    auto* guestHeading = signInLabel(storage, menu, hostAction, {cardLeft, 21, 240, 17, 2, 2}, "JUGADOR 2", 0.29f);
    auto* guestHint = lobby ? nullptr : signInLabel(storage, menu, hostAction, {cardLeft, 113, 240, 17, 2, 2},
                                                    "A/X/START O TAB: CONTINUAR  /  B/O O RETROCESO: SALIR", 0.26f);
    auto* emptySeat = signInLabel(storage, menu, hostAction, {cardLeft, 62, 240, 22, 2, 2},
                                  lobby ? "JUGADOR 2 AUSENTE" : "UNIRSE A LA PARTIDA", 0.31f);
    if (!titleLeft || !titleRight || !guestHeading || (!lobby && !guestHint) || !emptySeat) return {};
    U32 commonCount = 14;
    items[commonCount++] = titleLeft;
    items[commonCount++] = titleRight;
    items[commonCount++] = guestHeading;
    if (!appendProfileCard(storage, menu, items, commonCount, cardItems, rootItems, cardLeft, firstCardTop, false, hostAction)) {
        return {};
    }

    for (U32 i = 0; i < commonCount; ++i) joined[i] = waiting[i];
    U32 joinedCount = commonCount;
    if (guestHint) joined[joinedCount++] = guestHint;
    if (!appendProfileCard(storage, menu, joined, joinedCount, cardItems, rootItems, cardLeft, secondCardTop, true, hostAction)) {
        return {};
    }
    const U32 waitingCount = commonCount + 1;
    waiting[commonCount] = emptySeat;
    field<Byte**>(menu, menuItems) = waiting;
    field<U32>(menu, menuItemCount) = waitingCount;
    return {menu, waiting, joined, waitingCount, joinedCount,
            const_cast<Token*>(field<const Statement*>(hostAction, itemTextExpression)->tokens) + 1,
            const_cast<Token*>(field<const Statement*>(items[7], itemTextExpression)->tokens) + 1};
}

void updateGuestDisplay(const GuestDisplay& display, bool joined, const char* hostLabel, const char* guestLabel) {
    display.hostActionLabel->data = reinterpret_cast<U32>(hostLabel);
    display.guestStatus->data = reinterpret_cast<U32>(guestLabel);
    field<Byte**>(display.menu, menuItems) = joined ? display.joinedItems : display.waitingItems;
    field<U32>(display.menu, menuItemCount) = joined ? display.joinedCount : display.waitingCount;
}

void refreshGuestDisplay(MenuStorage& storage) {
    const bool guestPresent = storage.joinedPad != 0;
    const char* joinedLabel = nullptr;
    if (storage.joinedPad == keyboardSeat) joinedLabel = keyboardCardLabel;
    else if (storage.joinedPad >= 1 && storage.joinedPad <= 4) joinedLabel = joinedCardLabels[storage.joinedPad - 1];
    else if (storage.joinedPad >= 6 && storage.joinedPad <= 9) joinedLabel = joinedCardLabels[4 + (storage.joinedPad - 6)];

    updateGuestDisplay(storage.joinGuest, guestPresent,
                       guestPresent ? "CONTINUAR" : "ESPERANDO AL SEGUNDO JUGADOR",
                       guestPresent ? joinedLabel : storage.connectedMask ? pressToJoin : waitingPad);
    updateGuestDisplay(storage.lobbyGuest, guestPresent,
                       guestPresent ? "ELEGIR OPERACION" : "ESPERANDO AL MANDO DE J2",
                       guestPresent ? joinedLabel : "MANDO DESCONECTADO");
    field<const HandlerSet*>(storage.joinContinue, itemAction) =
        guestPresent ? storage.continueToLobby : nullptr;
    field<const HandlerSet*>(storage.lobbyContinue, itemAction) =
        guestPresent ? storage.chooseOperation : nullptr;
}

struct ConditionalEvent {
    const HandlerSet* handlers;
    const Statement* condition;
};

const char* findLevel(const HandlerSet* action, U32 depth = 0) {
    if (!action || action->count > 32 || !action->handlers || depth > 5) return nullptr;
    constexpr char marker[] = "\"setdvar\" \"ui_load_so_level\" \"";
    for (U32 i = 0; i < action->count; ++i) {
        const Handler* handler = action->handlers[i];
        if (!handler || !handler->data) continue;
        switch (handler->type) {
        case 0:
            for (const char* text = static_cast<const char*>(handler->data); *text; ++text) {
                if (startsWith(text, marker)) return text + sizeof(marker) - 1;
            }
            break;
        case 1:
            if (const auto* name = findLevel(static_cast<const ConditionalEvent*>(handler->data)->handlers, depth + 1)) return name;
            break;
        case 2:
            if (const auto* name = findLevel(static_cast<const HandlerSet*>(handler->data), depth + 1)) return name;
            break;
        }
    }
    return nullptr;
}

const HandlerSet* selectOperation(MenuStorage& storage, const char* name, bool survival) {
    char level[64];
    U32 length = 0;
    while (length < sizeof(level) - 1) {
        const char c = name[length];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) break;
        level[length++] = c;
    }
    if (length < 4 || name[length] != '"' || !startsWith(level, "so_")) return nullptr;
    level[length] = 0;
    auto* script = reserve<char>(storage, 384);
    if (!script) return nullptr;
    char* end = appendText(script, "\"play\" \"mouse_click\" ; \"setdvar\" \"solo_play\" 0 ; "
                                  "\"setdvar\" \"specialops\" 1 ; \"setdvar\" \"ui_online_coop\" 0 ; ");
    end = appendText(end, survival ? "\"setdvar\" \"so_survival\" 1 ; " : "\"setdvar\" \"so_survival\" 0 ; ");
    end = appendText(end, "\"setdvar\" \"ui_load_so_level\" \"");
    end = appendText(end, level);
    end = appendText(end, "\" ; \"setdvar\" \"coop_mapName\" \"");
    end = appendText(end, level);
    end = appendText(end, survival
        ? "\" ; \"close\" \"mw3_so_survival\" ; \"open\" \"mw3_so_survival_setup\" ; "
        : "\" ; \"close\" \"mw3_so_missions\" ; \"open\" \"mw3_so_mission_setup\" ; ");
    *end = 0;
    return appendScript(storage, script);
}

Byte* cloneMapPanel(MenuStorage& storage, const Byte* source, const HandlerSet* escape, bool survival) {
    const U32 expected = survival ? 131 : 201;
    if (!source || field<U32>(source, menuItemCount) != expected) return nullptr;
    const auto* sourceData = field<const Byte*>(source, 0);
    const auto* sourceItems = field<const Byte* const*>(source, menuItems);
    if (!sourceData || !sourceItems || !escape) return nullptr;
    auto* menu = reserve<Byte>(storage, menuSize);
    auto* data = reserve<Byte>(storage, menuDataSize);
    auto** items = reserve<Byte*>(storage, expected * sizeof(Byte*));
    if (!menu || !data || !items) return nullptr;
    copyBytes(menu, source, menuSize);
    copyBytes(data, sourceData, menuDataSize);
    field<const char*>(menu, 4) = survival ? "mw3_so_survival" : "mw3_so_missions";
    field<Byte*>(menu, 0) = data;
    field<Byte**>(menu, menuItems) = items;
    field<const HandlerSet*>(data, menuOnEscape) = escape;
    field<const HandlerSet*>(data, menuOnClose) = nullptr;
    field<const void*>(data, menuKeyHandlers) = nullptr;

    const auto* open = field<const HandlerSet*>(data, menuOnOpen);
    if (!open || !open->handlers || !open->count || open->count > 32) return nullptr;
    auto* localOpen = reserve<HandlerSet>(storage);
    auto** handlers = reserve<const Handler*>(storage, open->count * sizeof(Handler*));
    auto* focus = reserve<Handler>(storage);
    if (!localOpen || !handlers || !focus) return nullptr;
    *focus = {"\"focusfirst\" ; ", 0};
    U32 used = 0;
    for (U32 i = 0; i < open->count; ++i) {
        const Handler* handler = open->handlers[i];
        if (!handler) return nullptr;
        if (handler->type == 1 || handler->type == 2) continue;
        if (handler->type == 0) {
            const auto* command = static_cast<const char*>(handler->data);
            if (startsWith(command, "\"setdvar\" \"gettinglb_mini_lb\"")) continue;
            if (startsWith(command, "\"focusfirst\"")) handler = focus;
        }
        handlers[used++] = handler;
    }
    *localOpen = {used, handlers};
    field<const HandlerSet*>(data, menuOnOpen) = localOpen;

    U32 mapActions = 0;
    for (U32 i = 0; i < expected; ++i) {
        if (!sourceItems[i]) return nullptr;
        auto* row = reserve<Byte>(storage, itemSize);
        if (!row) return nullptr;
        copyBytes(row, sourceItems[i], itemSize);
        field<Byte*>(row, itemParent) = menu;
        const auto* original = field<const HandlerSet*>(row, itemAction);
        if (const auto* level = findLevel(original)) {
            const auto* action = selectOperation(storage, level, survival);
            if (!action) return nullptr;
            field<const HandlerSet*>(row, itemAction) = action;
            ++mapActions;
        } else if (original && i >= (survival ? 105u : 175u) && i != (survival ? 119u : 186u)) {
            field<const HandlerSet*>(row, itemAction) = nullptr;
        }
        items[i] = row;
    }
    return mapActions == (survival ? 16u : 48u) ? menu : nullptr;
}

struct NativeSaves {
    U32 accounts;
    bool activeOnDisk;
};

NativeSaves findNativeSaves() {
    using FindFirst = void* (__attribute__((stdcall)) *)(const char*, void*);
    using FindNext = int (__attribute__((stdcall)) *)(void*, void*);
    using FindClose = int (__attribute__((stdcall)) *)(void*);
    alignas(4) Byte record[320];
    void* search = api<FindFirst>(0x7E2194)("players2\\iw5_md202ef8d_*.stat", record);
    if (reinterpret_cast<U32>(search) == 0xFFFFFFFFu) return {};
    const auto* account = *reinterpret_cast<const Byte* const*>(0x1EFC584);
    const U32 activeLow = account ? field<U32>(account, 0x112) : 0;
    const U32 activeHigh = account ? field<U32>(account, 0x116) : 0;
    NativeSaves result{};
    do {
        const auto* name = reinterpret_cast<const char*>(record + 44);
        constexpr U32 accountStart = sizeof("iw5_md202ef8d_") - 1;
        U32 high = 0, low = 0, pos = accountStart;
        for (; pos - accountStart < 16; ++pos) {
            const unsigned char digit = name[pos];
            U32 value;
            if (digit >= '0' && digit <= '9') value = digit - '0';
            else if ((digit | 32) >= 'a' && (digit | 32) <= 'f') value = (digit | 32) - 'a' + 10;
            else break;
            high = (high << 4) | (low >> 28);
            low = (low << 4) | value;
        }
        if (pos == accountStart || !textEquals(name + pos, ".stat") ||
                (field<U32>(record, 0) & 0x10) ||
                field<U32>(record, 28) != 0 || field<U32>(record, 32) != 0x2014) continue;
        ++result.accounts;
        if (low == activeLow && high == activeHigh) result.activeOnDisk = true;
    } while (api<FindNext>(0x7E2190)(search, record));
    api<FindClose>(0x7E2320)(search);
    return result;
}

void loadInputApis(MenuStorage& storage) {
    using GetModule = Module (__attribute__((stdcall)) *)(const wchar_t*);
    using GetAddress = void* (__attribute__((stdcall)) *)(Module, const char*);
    using LoadLibraryExW = Module (__attribute__((stdcall)) *)(const wchar_t*, void*, U32);
    using LoadLibraryA = Module (__attribute__((stdcall)) *)(const char*);
    auto getAddress = api<GetAddress>(0x7E228C);
    const Module kernel = api<GetModule>(0x7E211C)(L"kernel32.dll");
    if (kernel) {
        const auto load = reinterpret_cast<LoadLibraryExW>(getAddress(kernel, "LoadLibraryExW"));
        const wchar_t* libraries[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const auto* dll : libraries) {
            const Module module = load ? load(dll, nullptr, 0x800) : nullptr;
            if (module) {
                storage.getPadState = reinterpret_cast<GetPadState>(getAddress(module, "XInputGetState"));
                if (storage.getPadState) break;
            }
        }
    }
    if (const Module user = api<GetModule>(0x7E211C)(L"user32.dll")) {
        storage.getKeyState = reinterpret_cast<GetKeyState>(getAddress(user, "GetAsyncKeyState"));
        storage.getWindowProcess = reinterpret_cast<GetWindowProcess>(getAddress(user, "GetWindowThreadProcessId"));
    }
    if (const Module winmm = api<LoadLibraryA>(0x7E2184)("winmm.dll")) {
        storage.joyGetPosEx = reinterpret_cast<JoyGetPosExFn>(getAddress(winmm, "joyGetPosEx"));
        storage.joyGetDevCapsA = reinterpret_cast<JoyGetDevCapsAFn>(getAddress(winmm, "joyGetDevCapsA"));
        storage.joyIsSonyMask = 0;
        storage.joyIsXInputMask = 0;
        for (U32 j = 0; storage.joyGetDevCapsA && j < 4u; ++j) {
            JoyCapsA caps{};
            if (storage.joyGetDevCapsA(j, &caps, sizeof(caps)) != 0) continue;
            if (caps.wMid == 0x054Cu || containsICase(caps.szPname, "wireless controller") ||
                containsICase(caps.szPname, "dualsense") || containsICase(caps.szPname, "dualshock")) {
                storage.joyIsSonyMask |= (1u << j);
            }
            if (caps.wMid == 0x045Eu || containsICase(caps.szPname, "xbox") || containsICase(caps.szPname, "xinput")) {
                storage.joyIsXInputMask |= (1u << j);
            }
        }
    }
}

bool menuHasFocus(const MenuStorage& storage) {
    using GetForeground = void* (__attribute__((stdcall)) *)();
    using GetProcess = U32 (__attribute__((stdcall)) *)();
    U32 owner = 0;
    const void* window = api<GetForeground>(0x7E2364)();
    return window && storage.getWindowProcess && storage.getWindowProcess(const_cast<void*>(window), &owner) &&
           owner == api<GetProcess>(0x7E2280)();
}

bool preparePanels(MenuStorage& storage, Byte* context, Byte* root) {
    const U32 count = field<U32>(context, menuListCount);
    if (count > 626) return false;
    auto** menus = reinterpret_cast<Byte**>(context + menuList);
    const Byte* source = nullptr;
    const Byte* textSource = nullptr;
    const Byte* survivalSource = nullptr;
    const Byte* missionSource = nullptr;
    const Byte* barracks = nullptr;
    for (U32 i = 0; i < count; ++i) {
        if (!menus[i]) continue;
        const auto* name = field<const char*>(menus[i], 4);
        if (textEquals(name, "popup_modechoice_simple")) source = menus[i];
        if (textEquals(name, "popmenu_specialops_difficulty")) textSource = menus[i];
        if (textEquals(name, "popmenu_specops_survival")) survivalSource = menus[i];
        if (textEquals(name, "popmenu_specops_mission")) missionSource = menus[i];
        if (textEquals(name, "specops_barracks")) barracks = menus[i];
    }
    if (!source || !textSource) return false;

    const NativeSaves saves = findNativeSaves();
    storage.nativeSaveCount = saves.accounts;
    const auto* cancel = appendScript(storage, cancelProfile);
    const auto* leaveJoin = appendScript(storage, returnFromJoin);
    const auto* backToJoin = appendScript(storage, returnToJoin);
    const auto* backToLobby = appendScript(storage, returnToLobby);
    const auto* backToModes = appendScript(storage, returnToModes);
    const auto* backToSurvival = appendScript(storage, returnToSurvival);
    const auto* backToMissions = appendScript(storage, returnToMissions);
    const auto* lobbyAction = appendScript(storage, openLobby);
    const auto* modeAction = appendScript(storage, openModes);
    const auto* rootItems = field<const Byte* const*>(root, menuItems);

    auto* profile = buildProfileManager(storage, textSource, rootItems, cancel);
    auto* join = cloneTextPanel(storage, textSource, "mw3_so_join", "JUGADORES LOCALES",
                           "CONTINUAR", "VOLVER A OPERACIONES", nullptr, leaveJoin, leaveJoin);
    auto* lobby = cloneTextPanel(storage, textSource, "mw3_so_lobby", "SALA LOCAL",
                            "ELEGIR OPERACION", "VOLVER A JUGADORES", modeAction, backToJoin, backToJoin);
    const GuestDisplay joinGuest = join ? arrangeSignIn(storage, join, rootItems, barracks, saves.activeOnDisk, false) : GuestDisplay{};
    const GuestDisplay lobbyGuest = lobby ? arrangeSignIn(storage, lobby, rootItems, barracks, saves.activeOnDisk, true) : GuestDisplay{};
    auto* modes = cloneModePanel(storage, source, appendScript(storage, openSurvival),
                                 appendScript(storage, openMissions), backToLobby, rootItems);
    auto* survival = cloneMapPanel(storage, survivalSource, backToModes, true);
    auto* missions = cloneMapPanel(storage, missionSource, backToModes, false);
    const auto* launchAction = appendScript(storage, launchSurvival);
    auto* survivalSetup = cloneTextPanel(storage, textSource, "mw3_so_survival_setup", "OPERACION SELECCIONADA",
                                     "INICIAR OPERACION", "VOLVER AL MAPA", launchAction, backToSurvival, backToSurvival);
    auto* missionSetup = cloneTextPanel(storage, textSource, "mw3_so_mission_setup", "DIFICULTAD LOCAL",
                                    "DIFICULTAD DE J1", "DIFICULTAD DE J2",
                                    appendScript(storage, openDifficultyP1),
                                    appendScript(storage, openDifficultyP2), backToMissions);

    auto* sUse = createSentinelMenu(storage, textSource, "mw3_so_prof_use");
    auto* sNext = createSentinelMenu(storage, textSource, "mw3_so_prof_next");
    auto* sNew = createSentinelMenu(storage, textSource, "mw3_so_prof_new");
    auto* sDel = createSentinelMenu(storage, textSource, "mw3_so_prof_del");
    auto* sSolo = createSentinelMenu(storage, textSource, "mw3_so_mode_solo");

    if (!profile || !joinGuest.menu || !lobbyGuest.menu || !modes || !survival || !missions || !survivalSetup ||
            !missionSetup || !lobbyAction || !modeAction || !launchAction || !sUse || !sNext || !sNew || !sDel || !sSolo) {
        storage.status = 0x309;
        return false;
    }
    Byte* setupPanels[] = {survivalSetup, missionSetup};
    for (auto* setup : setupPanels) {
        auto* background = field<Byte**>(setup, menuItems)[0];
        copyBytes(background, rootItems[0], itemSize);
        field<Byte*>(background, itemParent) = setup;
    }
    auto** joinItems = field<Byte**>(join, menuItems);
    auto** lobbyItems = field<Byte**>(lobby, menuItems);
    storage.joinGuest = joinGuest;
    storage.lobbyGuest = lobbyGuest;
    storage.joinContinue = joinItems[textPanelFirstButton];
    storage.continueToLobby = lobbyAction;
    storage.lobbyContinue = lobbyItems[textPanelFirstButton];
    storage.chooseOperation = modeAction;
    storage.profile = profile;
    storage.join = join;
    storage.lobby = lobby;
    storage.modes = modes;
    storage.survival = survival;
    storage.missions = missions;
    storage.survivalSetup = survivalSetup;
    storage.missionSetup = missionSetup;
    storage.actProfUse = sUse;
    storage.actProfNext = sNext;
    storage.actProfNew = sNew;
    storage.actProfDel = sDel;
    storage.actModeSolo = sSolo;

    menus[count] = profile;
    menus[count + 1] = join;
    menus[count + 2] = lobby;
    menus[count + 3] = modes;
    menus[count + 4] = survival;
    menus[count + 5] = missions;
    menus[count + 6] = survivalSetup;
    menus[count + 7] = missionSetup;
    menus[count + 8] = sUse;
    menus[count + 9] = sNext;
    menus[count + 10] = sNew;
    menus[count + 11] = sDel;
    menus[count + 12] = sSolo;
    field<U32>(context, menuListCount) = count + 13;
    refreshGuestDisplay(storage);
    return true;
}

// Unified 8-bit mask: bits 0..3 = XInput 0..3 (slot 1..4), bits 4..7 = PlayStation/DirectInput 0..3 (slot 6..9)
U32 bitToSlot(U32 bit) { return bit < 4u ? (bit + 1u) : (bit - 4u + 6u); }
U32 slotToBit(U32 slot) { return (slot >= 1u && slot <= 4u) ? (slot - 1u) : ((slot >= 6u && slot <= 9u) ? (slot - 6u + 4u) : 31u); }

U32 admitUnifiedPad(U32 joined, U32 previousConnected, U32 previousPressed,
                    U32 connected, U32 pressed, bool accepting) {
    const U32 jb = slotToBit(joined);
    if (joined && jb < 8u && (connected & (1u << jb))) return joined;
    const U32 edges = pressed & ~previousPressed & previousConnected & connected;
    return accepting && edges ? bitToSlot(static_cast<U32>(__builtin_ctz(edges))) : 0u;
}
} // namespace

extern "C" void prepare_specops_menu(void* context, Byte* menu) {
    if (reinterpret_cast<U32>(context) != contextAddress || !menu) return;
    auto& storage = *reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);

    // Handle instant sentinel callbacks first
    if (storage.status == 4) {
        if (menu == storage.actProfUse) {
            applySelectedProfile(storage, static_cast<const Byte*>(context));
            return;
        }
        if (menu == storage.actProfNext) { cycleNextProfile(storage); return; }
        if (menu == storage.actProfNew)  { createNewProfile(storage); return; }
        if (menu == storage.actProfDel)  { deleteSelectedProfile(storage); return; }
        if (menu == storage.actModeSolo) {
            // Explicitly clicked Solo Play -> completely disconnect Split Screen!
            storage.splitSessionActive = 0;
            storage.joinedPad = 0;
            return;
        }
    }

    if (menu == storage.profile) {
        ++storage.profileOpens;
        storage.deleteConfirmArmed = 0;
        syncActiveProfileMirror(storage);
        refreshProfileLabels(storage);
    }
    if (menu == storage.join) {
        ++storage.joinOpens;
        storage.splitSessionActive = 1; // Entered Split Screen flow explicitly!
        if (!storage.returningFromJoin) {
            storage.joinedPad = 0;
            storage.sampledMask = 0;
            storage.keyStateMask = 3u;
            refreshGuestDisplay(storage);
        }
        storage.returningFromJoin = true;
    }
    if (menu == storage.lobby || menu == storage.modes || menu == storage.survival ||
            menu == storage.missions || menu == storage.survivalSetup || menu == storage.missionSetup) {
        if (menu == storage.lobby) ++storage.lobbyOpens;
        storage.splitSessionActive = 1;
    }
    const char* mname = field<const char*>(menu, 4);
    if (textEquals(mname, "main_selection") || textEquals(mname, "popmenu_specops_survival") ||
            textEquals(mname, "popmenu_specops_mission") || textEquals(mname, "popup_modechoice_simple")) {
        storage.splitSessionActive = 0;
        storage.joinedPad = 0;
        syncActiveProfileMirror(storage);
    }
    if (!textEquals(mname, "main_specops")) return;

    if (!storage.returningFromJoin) {
        storage.splitSessionActive = 0;
        storage.joinedPad = 0;
    }

    ++storage.opens;
    syncActiveProfileMirror(storage);
    const auto* items = field<const Byte* const*>(menu, menuItems);
    if (items == storage.items) {
        storage.profilePending = !storage.returningFromJoin;
        storage.returningFromJoin = false;
        return;
    }
    if (field<U32>(menu, menuItemCount) != originalCount || !items ||
            !items[24] || !items[28] || !items[48] ||
            !textEquals(field<const char*>(items[24], 0), soloButtonName) ||
            !textEquals(field<const char*>(items[28], 0), "SPECOPS_BUTTON_LIST_3") ||
            !textEquals(field<const char*>(items[48], 0), "SPECOPS_BUTTON_LIST_8")) {
        storage.status = 1;
        return;
    }

    storage.arenaEnd = storage.arena;
    for (U32 i = 0; i < originalCount; ++i) {
        const Byte* item = items[i];
        if (i == 24) {
            // Clone Solo Play button so clicking Solo explicitly fires actModeSolo sentinel
            auto* soloClone = reserve<Byte>(storage, itemSize);
            if (!soloClone) { storage.status = 2; return; }
            copyBytes(soloClone, item, itemSize);
            const auto* origAct = field<const HandlerSet*>(soloClone, itemAction);
            field<const HandlerSet*>(soloClone, itemAction) = prependScript(storage, actSoloSentinel, origAct);
            item = soloClone;
        } else if (i == separator || (i >= insertAt && i < lastButtonEnd)) {
            auto* shifted = reserve<Byte>(storage, itemSize);
            if (!shifted) { storage.status = 2; return; }
            copyBytes(shifted, item, itemSize);
            const U32 row = i == separator ? 4 : (i - firstButton) / itemsPerRow;
            if (!moveDown(storage, shifted, row) ||
                    (field<U32>(shifted, itemType) == 1 && !updateFocus(storage, shifted, row))) {
                storage.status = 0x100 + i;
                return;
            }
            item = shifted;
        }
        storage.items[i < insertAt ? i : i + itemsPerRow] = item;
    }

    for (U32 i = 0; i < itemsPerRow; ++i) {
        auto* part = reserve<Byte>(storage, itemSize);
        if (!part) { storage.status = 3; return; }
        copyBytes(part, items[insertAt - itemsPerRow + i], itemSize);
        if (!moveDown(storage, part, splitRow - 1) ||
                (i == 0 && !updateFocus(storage, part, splitRow - 1, true)) ||
                ((i == 1 || i == 2) && !bindSplitIcon(storage, part))) {
            storage.status = 0x210 + i;
            return;
        }
        if (i == 0) {
            field<const char*>(part, 0) = newButtonName;
            field<const HandlerSet*>(part, itemAction) = appendScript(storage, actionScript);
        }
        if ((i == 0 && !field<const HandlerSet*>(part, itemAction)) ||
                (i == 3 && !setLabel(storage, part, newLabel))) {
            storage.status = 0x200 + i;
            return;
        }
        storage.items[insertAt + i] = part;
    }

    storage.status = 0x300;
    if (!preparePanels(storage, static_cast<Byte*>(context), menu)) return;
    field<const Byte* const*>(menu, menuItems) = storage.items;
    field<U32>(menu, menuItemCount) = originalCount + itemsPerRow;
    storage.activeMenu = menu;
    storage.profilePending = true;
    storage.status = 4;
}

extern "C" void poll_specops_join() {
    auto& storage = *reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    const auto* context = reinterpret_cast<const Byte*>(contextAddress);
    const U32 count = field<U32>(context, menuStackCount);

    bool inSpecOps = false, showingProfile = false, joining = false, inRoom = false;
    if (count > 0 && count <= 16) {
        for (U32 i = 0; i < count; ++i) {
            const auto* active = field<const Byte*>(context, menuStack + i * sizeof(Byte*));
            if (active == storage.activeMenu) inSpecOps = true;
            if (active == storage.profile) showingProfile = true;
            if (active == storage.join) joining = true;
            if (active == storage.lobby || active == storage.modes || active == storage.survival ||
                    active == storage.missions || active == storage.survivalSetup || active == storage.missionSetup) {
                inRoom = true;
            }
        }
    }

#ifdef GUEST_INPUT_ADDRESS
    // Run unified native Xbox & PlayStation P1 controller polling across EVERY UI menu from boot!
    U32 unifiedMask = 0u;
    const bool anyUiOpen = (count > 0 && count <= 16) ||
                           ((*reinterpret_cast<const U32*>(P1_KEYCATCHERS_ADDRESS) & 0x10u) != 0u);
    if (anyUiOpen) {
        using UnifiedInputFn = U32 (__cdecl *)(void*, void*, void*, void*, U32, U32, U32, void*);
        U32 navFlags = 0xA0000000u | 2u; // menu-wide controller mode + uiOpen
        if (joining && !inRoom) navFlags |= 1u;
        if (storage.splitSessionActive) navFlags |= 8u;
        unifiedMask = reinterpret_cast<UnifiedInputFn>(GUEST_INPUT_ADDRESS)(
            nullptr, nullptr, nullptr,
            reinterpret_cast<void*>(GUEST_INPUT_STATE_ADDRESS),
            storage.joinedPad, 16u, navFlags, nullptr);
    }
#endif

    if (storage.status != 4) return;

    // Periodically mirror native .stat updates to the active profile safely (every 2s)
    using GetTicks = U32 (__attribute__((stdcall)) *)();
    const U32 now = api<GetTicks>(0x7E224C)();
    if (now - storage.lastMirrorTick >= 2000u) {
        storage.lastMirrorTick = now;
        syncActiveProfileMirror(storage);
    }

    if (!count || count > 16) {
        storage.profilePending = false;
        return;
    }
    if (storage.profilePending) {
        if (!inSpecOps || showingProfile) {
            storage.profilePending = false;
        } else {
            const auto* top = field<const Byte*>(context, menuStack + (count - 1) * sizeof(Byte*));
            if (top != storage.activeMenu && !textEquals(field<const char*>(top, 4), "main_selection")) return;
            storage.profilePending = false;
            using NamedMenu = void (*)(const Byte*, const char*);
            reinterpret_cast<NamedMenu>(0x5262A0)(context, "main_selection");
            reinterpret_cast<NamedMenu>(0x544A50)(context, "mw3_so_profile");
            return;
        }
    }
    if (!joining && !inRoom) return;

    if (now - storage.lastPoll < 16u) return;
    storage.lastPoll = now;
    ++storage.padPolls;
    if (!storage.xinputChecked) {
        loadInputApis(storage);
        storage.xinputChecked = 1;
    }
#ifdef GUEST_INPUT_ADDRESS
    const U32 connected = unifiedMask & 0xFFu;
    const U32 pressed = (unifiedMask >> 8) & 0xFFu;
    const U32 backPressed = (unifiedMask >> 16) & 0xFFu;
#else
    U32 connected = 0, pressed = 0, backPressed = 0;
    for (U32 i = 0; storage.getPadState && i < 4u; ++i) {
        PadState pad;
        if (storage.getPadState(i, &pad) != 0) continue;
        connected |= 1u << i;
        if (pad.buttons & 0x1010u) pressed |= 1u << i;
        if (pad.buttons & 0x2000u) backPressed |= 1u << i;
    }
    for (U32 j = 0; storage.joyGetPosEx && j < 4u; ++j) {
        if (storage.getPadState && (storage.joyIsXInputMask & (1u << j))) continue;
        JoyInfoEx ji{};
        ji.dwSize = sizeof(ji);
        ji.dwFlags = 0x000000FFu;
        if (storage.joyGetPosEx(j, &ji) != 0) continue;
        const U32 bit = 4u + j;
        connected |= 1u << bit;
        const bool isSony = (storage.joyIsSonyMask & (1u << j)) != 0;
        const U32 confirmMask = isSony ? ((1u << 1) | (1u << 9)) : ((1u << 0) | (1u << 9));
        const U32 cancelMask = isSony ? (1u << 2) : (1u << 1);
        if (ji.dwButtons & confirmMask) pressed |= 1u << bit;
        if (ji.dwButtons & cancelMask) backPressed |= 1u << bit;
    }
#endif

    const bool focused = menuHasFocus(storage);
    const bool tabDown = focused && storage.getKeyState && (storage.getKeyState(0x09) < 0);
    const bool backKeyDown = focused && storage.getKeyState && (storage.getKeyState(0x08) < 0);
    const bool tabPressed = tabDown && !(storage.keyStateMask & 1u);
    const bool backKeyPressed = backKeyDown && !(storage.keyStateMask & 2u);

    const U32 oldPad = storage.joinedPad;
    const U32 newPresses = pressed & ~storage.pressedMask;
    if (oldPad == keyboardSeat) {
        storage.joinedPad = keyboardSeat;
        if (joining && !inRoom && backKeyPressed) storage.joinedPad = 0;
    } else {
        storage.joinedPad = admitUnifiedPad(oldPad, storage.sampledMask, storage.pressedMask,
                                            connected, pressed, joining && !inRoom);
        const U32 ob = slotToBit(oldPad);
        if (joining && !inRoom && oldPad && ob < 8u && ((backPressed & ~storage.backPressedMask) & (1u << ob))) {
            storage.joinedPad = 0;
        }
        if (joining && !inRoom && storage.joinedPad == 0 && tabPressed) {
            storage.joinedPad = keyboardSeat;
        }
    }
    storage.keyStateMask = (tabDown ? 1u : 0u) | (backKeyDown ? 2u : 0u);
    storage.connectedMask = connected;
    storage.pressedMask = pressed;
    storage.backPressedMask = backPressed;
    storage.sampledMask = connected;

    refreshGuestDisplay(storage);
    const U32 ob = slotToBit(oldPad);
    const bool padContinue = oldPad != 0 && oldPad != keyboardSeat && storage.joinedPad == oldPad &&
                             ob < 8u && ((newPresses & (1u << ob)) != 0);
    const bool keyboardContinue = oldPad == keyboardSeat && storage.joinedPad == keyboardSeat && tabPressed;
    if (joining && !inRoom && (padContinue || keyboardContinue)) {
        using RunAction = void (*)(const Byte*, Byte*, const HandlerSet*);
        reinterpret_cast<RunAction>(0x61D050)(context, storage.joinContinue, storage.continueToLobby);
    }
}
