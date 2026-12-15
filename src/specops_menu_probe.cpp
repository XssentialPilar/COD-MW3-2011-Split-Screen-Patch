// Runs on the original UI thread just before a menu opens, plus every UI frame.
// Implements:
// - Optional profile selection from sign-in and atomic per-profile saves
// - Complete decoupling of Solo Play vs Split Screen (splitSessionActive at +64)
// - Native Xbox (XInput) + PlayStation (DS3/DS4/DualSense via winmm) + Keyboard (Tab) join support
#include "split_profile_store.hpp"
#include "split_local_menu.h"
#include "../pads/pad_api.h"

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
// The native stack insertion at 61A979 sorts by the byte at data + D0.
// Include that byte and its alignment padding in every cloned menu.
constexpr U32 menuDataSize = 0xD4;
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
};

struct ProfileDisplay {
    Token* statusLabel;
    Token* useLabel;
    Token* switchLabel;
    Token* createLabel;
    Token* deleteLabel;
};

struct NativeWriteTimes {
    struct Time { U32 low, high; };
    Time file[split_profiles::groups];
    U32 mask;
    Time latest;
};

namespace operation_room { struct State; }
namespace prompts { struct State; }
struct MenuStorage {
    U32 status;            // +0
    U32 opens;             // +4
    const Byte* activeMenu;// +8
    Byte* arenaEnd;        // +12
    U32 profileOpens;      // +16
    U32 joinOpens;         // +20
    U32 modeOpens;        // +24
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
    Byte* profileOptions;
    const HandlerSet* chooseMode;
    Byte* joinContinue;
    GuestDisplay joinGuest;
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
    U32 mirroredProfile;
    NativeWriteTimes mirroredTimes;
    bool returningFromJoin;
    bool profLoaded;
    bool profileIoFailed;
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
    U32 pendingMapInput;   // The split setup screen still owns input during the map load.
    U32 guestModal; // J2's pending popup configstring index + 1.
    U32 guestReplied;
    U32 postedMenu, readMenu;
    U32 guestMenuCommands[128];
    Byte* guestSelect;
    Byte* devicePanel;
    Byte* joinEvent[3];
    const HandlerSet* hostProfile;
    const HandlerSet* hostDevice;
    const HandlerSet* guestProfile;
    const HandlerSet* closePanel;
    U32 joinKeys, pendingJoin, guestId, guestChoice;
    Byte* guestPreview;
    Byte** registeredItems;
    U32 registeredCount;
    Byte* guestDevicePanel;
    const HandlerSet* guestDevice;
    Token *guestName, *guestRank, *guestBadge, *guestChoiceLabel;
    operation_room::State* front;
    prompts::State* prompts;
    char guestNameText[32], guestChoiceText[64], rankText[8];
    Byte* campaignMission;
    Byte* guestContinue;
    const HandlerSet *soNext,*soBack,*campaignNext,*campaignBack;
    const Byte* campaignItems[36];
    const Byte* items[originalCount + itemsPerRow];
    alignas(4) Byte arena[0xDE800];
    const Byte* campaignPaintMenu;
    U32 campaignPlacement;
    const Byte* campaignPointerMenu;
    float campaignX, campaignY;
};
static_assert(__builtin_offsetof(MenuStorage, joinedPad) == 40);
static_assert(__builtin_offsetof(MenuStorage, splitSessionActive) == 64);
static_assert(sizeof(MenuStorage) <= SPLIT_MENU_OFFSET);

constexpr char newButtonName[] = "SPECOPS_BUTTON_LIST_SPLIT";
constexpr char soloButtonName[] = "SPECOPS_BUTTON_LIST_2";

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
constexpr char openModes[] =
    "\"play\" \"mouse_click\" ; \"close\" \"mw3_so_join\" ; \"open\" \"mw3_so_modes\" ; ";
constexpr char openSurvival[] =
    "\"play\" \"mouse_click\" ; \"close\" \"self\" ; \"close\" \"mw3_so_modes\" ; "
    "\"setdvar\" \"ui_is_so_dlc\" 0 ; \"open\" \"mw3_so_survival\" ; ";
constexpr char openMissions[] =
    "\"play\" \"mouse_click\" ; \"close\" \"self\" ; \"close\" \"mw3_so_modes\" ; "
    "\"setdvar\" \"ui_is_so_dlc\" 0 ; \"open\" \"mw3_so_missions\" ; ";
constexpr char returnToJoin[] = "\"close\" \"self\" ; \"open\" \"mw3_so_join\" ; ";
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

constexpr U32 keyboardSeat = 5;
constexpr char returnFromJoin[] = "\"close\" \"self\" ; \"open\" \"main_specops\" ; ";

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

#include "split_languages.hpp"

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

using NativeStatPaths = split_profiles::Paths;
using FileResult = split_profiles::Result;

bool getAllNativeStatPaths(NativeStatPaths& paths) {
    U32 high=0, low=0;
    getCurrentXuid(high, low);
    if (!(high || low)) return false;
    const char* prefixes[] = {"iw5_md202ef8d","iw5_md202ef8d.bak",
        "iw5_md202ef8d_0_0","iw5_md202ef8d_0_0.bak","iw5_md202ef8d_0_5","iw5_md202ef8d_0_5.bak",
        "iw5_md202ef8d_0_6","iw5_md202ef8d_0_6.bak"};
    for (U32 i=0;i<split_profiles::groups;++i) buildNativeStatPath(paths.file[i],prefixes[i],high,low);
    return true;
}

// Flush live in-memory player stats into native encrypted .stat + .bak files immediately
bool flushEngineStatsToDisk() {
    auto* loaded = reinterpret_cast<Byte*>(0x17668B1);
    auto* dirty1 = reinterpret_cast<Byte*>(0x17668B3);
    auto* dirty2 = reinterpret_cast<Byte*>(0x17668B5);
    auto* busy   = reinterpret_cast<Byte*>(0x17668B6);
    if (*busy) return false;
    if (*loaded) {
        *dirty1 = 1u;
        *dirty2 = 1u;
        using SaveStatsFn = void (__cdecl *)(int);
        reinterpret_cast<SaveStatsFn>(0x484990)(0);
    }
    return !*busy;
}

// The native reader initializes the stats buffer before it handles a missing
// profile. Calling its internal reset directly can clear an uninitialized buffer.
void reloadEngineStatsFromDisk() {
    using ReadStatsFn = void (__cdecl *)(int);
    reinterpret_cast<ReadStatsFn>(0x4E7BB0)(0);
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

bool readNativeTimes(const NativeStatPaths& paths, NativeWriteTimes& result) {
    result = {};
    for (U32 i=0; i<split_profiles::groups; ++i) {
        auto& t = result.file[i];
        if (!getFileWriteTime(paths.file[i],t.low,t.high)) {
            if (split_profiles::error()!=FileResult::absent) return false;
            continue;
        }
        result.mask |= 1u<<i;
        if (t.high>result.latest.high || (t.high==result.latest.high && t.low>result.latest.low))
            result.latest=t;
    }
    return true;
}

bool sameWriteTimes(const NativeWriteTimes& a,const NativeWriteTimes& b) {
    if (a.mask!=b.mask) return false;
    for (U32 i=0;i<split_profiles::groups;++i)
        if (a.file[i].low!=b.file[i].low || a.file[i].high!=b.file[i].high) return false;
    return true;
}

constexpr char database[]="players2\\mw3ss_profiles\\profiles.dat";
constexpr char backupDb[]="players2\\mw3ss_profiles\\profiles.dat.bak";
constexpr char switchJournal[]="players2\\mw3ss_profiles\\switch.pending";

FileResult readDatabase(const char* path,ProfileDatabase& db) {
    const auto r=split_profiles::exact(path,&db,sizeof(db));
    if (r!=FileResult::ok) return r;
    if (db.magic!=PROFILE_DB_MAGIC || db.version!=1 || !db.count || db.count>MAX_PROFILES ||
        db.checksum!=computeDbChecksum(db)) return FileResult::failed;
    bool found=false;
    for (U32 i=0;i<db.count;++i) {
        const auto& row=db.entries[i];
        if (!row.id || row.id>=db.nextId || row.name[sizeof(row.name)-1]) return FileResult::failed;
        for (U32 j=0;j<i;++j) if (db.entries[j].id==row.id) return FileResult::failed;
        if (row.id==db.activeId) found=true;
    }
    return found ? FileResult::ok : FileResult::failed;
}

bool saveProfileDb(MenuStorage& storage) {
    ensureProfileDirs();
    auto& db=storage.profDb;
    db.magic=PROFILE_DB_MAGIC;
    db.version=1;
    db.checksum=computeDbChecksum(db);
    ProfileDatabase previous{};
    const auto old=readDatabase(database,previous);
    if (old==FileResult::ok && !split_profiles::writeAtomic(backupDb,&previous,sizeof(previous))) return false;
    if (!split_profiles::writeAtomic(database,&db,sizeof(db))) return false;
    if (old==FileResult::absent) split_profiles::writeAtomic(backupDb,&db,sizeof(db));
    return true;
}

bool snapshotActiveToProfile(MenuStorage& storage,U32 id,bool flushLive=true) {
    NativeStatPaths native{};
    if (!id || !getAllNativeStatPaths(native) || (flushLive && !flushEngineStatsToDisk())) return false;
    char index[128];
    buildProfileFilePath(index,id,".generation");
    bool hasStats=false;
    for (U32 i=0;i<storage.profDb.count;++i)
        if (storage.profDb.entries[i].id==id) hasStats=storage.profDb.entries[i].hasStatFile!=0;
    return split_profiles::capture(index,native,!hasStats);
}

bool loadGeneration(MenuStorage& storage,U32 id,NativeStatPaths& native) {
    char index[128];
    buildProfileFilePath(index,id,".generation");
    auto result=split_profiles::restore(index,native);
    if (result!=FileResult::absent) return result==FileResult::ok;

    // Existing releases stored three stats files and one main backup.
    NativeStatPaths old{};
    const char* suffix[]={".stat",".stat.bak","_0_0.stat","_0_0.stat",
                         "_0_5.stat","_0_5.stat","_0_6.stat","_0_6.stat"};
    for (U32 i=0;i<split_profiles::groups;++i) buildProfileFilePath(old.file[i],id,suffix[i]);
    split_profiles::File main(old.file[0]);
    if (!main.valid() && split_profiles::error()!=FileResult::absent) return false;
    split_profiles::File backup(old.file[1]);
    if (!backup.valid() && split_profiles::error()!=FileResult::absent) return false;
    if (!main.valid() && backup.valid()) buildProfileFilePath(old.file[0],id,".stat.bak");
    if (main.valid() && !backup.valid()) buildProfileFilePath(old.file[1],id,".stat");
    bool saved=false;
    for (U32 i=0;i<storage.profDb.count;++i)
        if (storage.profDb.entries[i].id==id) saved=storage.profDb.entries[i].hasStatFile!=0;
    return split_profiles::capture(index,old,!saved) &&
           split_profiles::restore(index,native)==FileResult::ok;
}

bool recoverSwitch(MenuStorage& storage) {
    U32 previous=0;
    const auto r=split_profiles::exact(switchJournal,&previous,sizeof(previous));
    if (r==FileResult::absent) return true;
    if (r!=FileResult::ok || !previous) return false;
    if (storage.profDb.activeId==previous) {
        NativeStatPaths native{};
        if (!getAllNativeStatPaths(native)) return false;
        if (!loadGeneration(storage,previous,native)) return false;
        reloadEngineStatsFromDisk();
    }
    return split_profiles::removeFile(switchJournal);
}

void loadProfileDb(MenuStorage& storage) {
    if (storage.profLoaded) return;
    NativeStatPaths original{};
    if (!getAllNativeStatPaths(original)) { storage.profileIoFailed=true; return; }
    ensureProfileDirs();
    auto first=readDatabase(database,storage.profDb);
    if (first!=FileResult::ok) {
        auto second=readDatabase(backupDb,storage.profDb);
        if (second!=FileResult::ok) {
            storage.profDb={};
            if (first!=FileResult::absent || second!=FileResult::absent) {
                storage.profileIoFailed=true;
                return;
            }
            auto& db=storage.profDb;
            db.count=1; db.nextId=2; db.activeId=1;
            db.entries[0].id=1;
            appendText(db.entries[0].name,"PROFILE 1");
            NativeWriteTimes times{};
            if (!readNativeTimes(original,times)) { storage.profileIoFailed=true; return; }
            db.entries[0].hasStatFile=times.mask!=0;
            db.entries[0].lastSaveLow=times.latest.low;
            db.entries[0].lastSaveHigh=times.latest.high;
            if (!snapshotActiveToProfile(storage,1,false)) { storage.profileIoFailed=true; return; }
            if (!saveProfileDb(storage)) { storage.profileIoFailed=true; return; }
        }
    }
    if (!recoverSwitch(storage)) { storage.profileIoFailed=true; return; }
    storage.profileIoFailed=false;
    storage.profLoaded=true;
    storage.selectedIdx=0;
    for (U32 i=0;i<storage.profDb.count;++i)
        if (storage.profDb.entries[i].id==storage.profDb.activeId) storage.selectedIdx=i;
    storage.mirroredProfile=0;
}

void syncActiveProfileMirror(MenuStorage& storage) {
    if (!storage.profLoaded || !storage.profDb.activeId || !recoverSwitch(storage)) return;
    NativeStatPaths nat{};
    NativeWriteTimes current{};
    if (!getAllNativeStatPaths(nat) || !readNativeTimes(nat,current)) {
        storage.profileIoFailed=true;
        return;
    }
    const U32 id=storage.profDb.activeId;
    if (storage.mirroredProfile==id && sameWriteTimes(current,storage.mirroredTimes)) return;
    if (!snapshotActiveToProfile(storage,id,false)) { storage.profileIoFailed=true; return; }
    for (U32 i=0;i<storage.profDb.count;++i) {
        auto& row=storage.profDb.entries[i];
        if (row.id!=id) continue;
        if (row.hasStatFile!=(current.mask!=0) || row.lastSaveLow!=current.latest.low ||
            row.lastSaveHigh!=current.latest.high) {
            const auto previous=row;
            row.hasStatFile=current.mask!=0;
            row.lastSaveLow=current.latest.low;
            row.lastSaveHigh=current.latest.high;
            if (!saveProfileDb(storage)) { row=previous; storage.profileIoFailed=true; return; }
        }
        storage.mirroredProfile=id;
        storage.mirroredTimes=current;
        storage.profileIoFailed=false;
        return;
    }
}

void refreshProfileLabels(MenuStorage& storage) {
    if (!storage.profDisp.useLabel) return;
    loadProfileDb(storage);
    if (storage.selectedIdx >= storage.profDb.count) storage.selectedIdx = 0;
    const ProfileEntry& cur = storage.profDb.entries[storage.selectedIdx];

    char* p = appendText(storage.lblStatusBuf, tr("ACTIVE: "));
    for (U32 i=0;i<storage.profDb.count;++i) {
        const auto& active=storage.profDb.entries[i];
        if (active.id!=storage.profDb.activeId) continue;
        p=appendText(p,active.name);
        appendText(p,active.hasStatFile ? tr("  [SAVED]") : tr("  [NEW PROFILE]"));
        break;
    }

    if (storage.profileIoFailed) appendText(storage.lblStatusBuf,tr("SAVE UNAVAILABLE"));
    p = appendText(storage.lblUseBuf, tr("USE PROFILE: "));
    appendText(p, cur.name);

    p = appendText(storage.lblSwitchBuf, tr("CHANGE PROFILE ("));
    p = appendUint(p, storage.selectedIdx + 1u);
    p = appendText(p, " / ");
    p = appendUint(p, storage.profDb.count);
    appendText(p, ")");

    if (storage.deleteConfirmArmed) {
        p = appendText(storage.lblDeleteBuf, tr("CONFIRM DELETE: "));
        appendText(p, cur.name);
    } else {
        appendText(storage.lblDeleteBuf, tr("DELETE SELECTED PROFILE"));
    }

    storage.profDisp.statusLabel->data = reinterpret_cast<U32>(storage.lblStatusBuf);
    storage.profDisp.useLabel->data = reinterpret_cast<U32>(storage.lblUseBuf);
    storage.profDisp.switchLabel->data = reinterpret_cast<U32>(storage.lblSwitchBuf);
    storage.profDisp.deleteLabel->data = reinterpret_cast<U32>(storage.lblDeleteBuf);
}

bool switchProfile(MenuStorage& storage,U32 id) {
    auto& db=storage.profDb;
    if (!storage.profLoaded || !recoverSwitch(storage)) return false;
    const U32 previous=db.activeId;
    if (id==previous) return true;
    if (!snapshotActiveToProfile(storage,previous) ||
        !split_profiles::writeAtomic(switchJournal,&previous,sizeof(previous))) return false;
    NativeStatPaths native{};
    if (getAllNativeStatPaths(native) && loadGeneration(storage,id,native)) {
        reloadEngineStatsFromDisk();
        db.activeId=id;
        if (saveProfileDb(storage)) {
            storage.mirroredProfile=0;
            split_profiles::removeFile(switchJournal);
            return true;
        }
        db.activeId=previous;
    }
    if (!recoverSwitch(storage)) storage.profLoaded=false;
    return false;
}

void applySelectedProfile(MenuStorage& storage,const Byte* context) {
    loadProfileDb(storage);
    if (!storage.profLoaded || storage.selectedIdx>=storage.profDb.count ||
        !switchProfile(storage,storage.profDb.entries[storage.selectedIdx].id)) {
        storage.profileIoFailed=true;
        refreshProfileLabels(storage);
        return;
    }
    storage.profileIoFailed=false;
    storage.deleteConfirmArmed=0;
    refreshProfileLabels(storage);

    // The profile picker only exists over the local sign-in panel.
    using NamedMenu = void (*)(const Byte*, const char*);
    reinterpret_cast<NamedMenu>(0x5262A0)(context, "mw3_so_host");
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
    if (!storage.profLoaded || storage.profDb.count >= MAX_PROFILES) {
        refreshProfileLabels(storage);
        return;
    }
    const U32 idx = storage.profDb.count++;
    const U32 id = storage.profDb.nextId++;
    ProfileEntry& e = storage.profDb.entries[idx];
    zeroBytes(reinterpret_cast<Byte*>(&e), sizeof(e));
    e.id = id;
    e.hasStatFile = 0;
    char* p = appendText(e.name, "PROFILE ");
    appendUint(p, id);
    storage.selectedIdx = idx;
    if (!saveProfileDb(storage)) { --storage.profDb.count; --storage.profDb.nextId; storage.selectedIdx=0; storage.profileIoFailed=true; }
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
    if (!storage.profLoaded) return;
    const auto original=storage.profDb;
    auto& db=storage.profDb;
    if (db.count==1) {
        auto& next=db.entries[1];
        next={};
        next.id=db.nextId++;
        appendUint(appendText(next.name,"PROFILE "),next.id);
        ++db.count;
    }
    if (db.activeId==delId) {
        U32 next=db.entries[storage.selectedIdx ? 0 : 1].id;
        if (!switchProfile(storage,next)) {
            db=original; storage.profileIoFailed=true; refreshProfileLabels(storage); return;
        }
    }
    const auto beforeRemoval=db;
    for (U32 i=storage.selectedIdx;i+1<db.count;++i) db.entries[i]=db.entries[i+1];
    --db.count;
    if (!saveProfileDb(storage)) {
        db=beforeRemoval; storage.profileIoFailed=true;
    } else {
        storage.selectedIdx=0;
        // Only remove generations after both indexes no longer reference this ID.
        storage.profileIoFailed=!split_profiles::writeAtomic(backupDb,&db,sizeof(db));
        if (!storage.profileIoFailed) {
            char path[128];
            buildProfileFilePath(path,delId,".generation");
            storage.profileIoFailed=!split_profiles::erase(path);
            const char* legacy[]={".stat",".stat.bak","_0_0.stat","_0_5.stat","_0_6.stat"};
            for (auto suffix : legacy) {
                buildProfileFilePath(path,delId,suffix);
                if (!split_profiles::removeFile(path)) storage.profileIoFailed=true;
            }
        }
    }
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

Statement* copyStatement(MenuStorage& storage, const Statement* source,U32 limit=64) {
    if (!source || !source->tokens || !source->count || source->count > limit) return nullptr;
    auto* clone = reserve<Statement>(storage, statementSize);
    auto* tokens = reserve<Token>(storage, source->count * sizeof(Token));
    if (!clone || !tokens) return nullptr;
    copyBytes(reinterpret_cast<Byte*>(clone), reinterpret_cast<const Byte*>(source), statementSize);
    copyBytes(reinterpret_cast<Byte*>(tokens), reinterpret_cast<const Byte*>(source->tokens),
              source->count * sizeof(Token));
    clone->tokens = tokens;
    return clone;
}

// IW5 keeps an item index in menuData, independent of the visible row
// tracked by the sidebar script. Preserve the original item across inserts.
void shiftMenuCursor(Byte* menu,U32 at,U32 count) {
    auto* data=field<Byte*>(menu,0);
    if (!data) return;
    auto& cursor=field<U32>(data,0x68);
    if (cursor>=at && cursor<field<U32>(menu,menuItemCount)) cursor+=count;
}

// Campaign has a button and a caption for each action. A row is centred
// on the native highlight, including its equal top and bottom gutters.
// Use the caption's evaluated location even if the button still has last
// frame's expression (navigation, a list insertion, or a resolution change).
namespace campaign_rows {
constexpr float pitch=20.f, barHeight=17.333f, barInset=2.f;
constexpr float gutter=(pitch-barHeight)*.5f;
constexpr U32 primary=0xB4DC90, fullscreen=0xB4DD70;

bool campaign(const Byte* menu) {
    return menu && textEquals(field<const char*>(menu,4),"main_campaign");
}

bool layout(const Byte* menu,const Byte* item,Rect& row) {
    if (!item || field<U32>(item,itemType)!=1) return false;
    const auto& hit=field<Rect>(item,4);
    const auto* id=field<const char*>(item,0);
    if (!id || !startsWith(id,"CAMPAIGN_BUTTON_LIST_") || hit.horizontal!=1 ||
        hit.vertical!=1 || hit.height!=pitch) return false;
    const U32 n=field<U32>(menu,menuItemCount);
    auto** list=field<Byte**>(menu,menuItems);
    if (!list || n>640) return false;
    for (U32 i=0;i+1<n;++i) {
        if (list[i]!=item || !list[i+1]) continue;
        const auto& caption=field<Rect>(list[i+1],4);
        if (caption.horizontal!=1 || caption.vertical!=1 || caption.height<19 ||
            caption.height>pitch || caption.width<=0) return false;
        row=hit;
        row.y=caption.y+barInset-gutter;
        return true;
    }
    return false;
}

const float* placement(const Byte* menu) {
    const auto& s=*reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS);
    // The draw scope may already be gone when the next input event arrives.
    // Remember the slot, never its old dimensions.
    const U32 slot=s.campaignPaintMenu==menu && s.campaignPlacement==fullscreen ?
        fullscreen : primary;
    const auto* p=reinterpret_cast<const float*>(slot);
    return p[0]>0 && p[1]>0 && p[2]>0 && p[3]>0 ? p : nullptr;
}

int pixel(float value) {
    return static_cast<int>(value+(value<0 ? -.5f : .5f));
}

int contains(const Byte* menu,const Byte* item,float x,float y) {
    Rect r;
    if (!layout(menu,item,r)) return -1;
    const float* p=placement(menu);
    if (!p) return -1;
    // Cursor uses full virtual units (alignment 4), rows use the safe
    // area (alignment 1). Round each edge once, in the same pixel space.
    const int px=pixel(x*p[2]), py=pixel(y*p[3]);
    return px>=pixel(p[14]+r.x*p[0]) && px<pixel(p[14]+(r.x+r.width)*p[0]) &&
           py>=pixel(p[15]+r.y*p[1]) && py<pixel(p[15]+(r.y+pitch)*p[1]);
}

Byte* active(Byte* ctx) {
    const U32 n=field<U32>(ctx,menuStackCount);
    if (!n || n>16) return nullptr;
    auto* menu=field<Byte*>(ctx,menuStack+4*(n-1));
    return campaign(menu) ? menu : nullptr;
}
}

extern "C" int split_campaign_hit(const Rect* rect,float x,float y) {
    const auto* item=reinterpret_cast<const Byte*>(rect)-4;
    if (field<U32>(item,itemType)!=1) return -1;
    const auto* menu=field<const Byte*>(item,itemParent);
    return campaign_rows::campaign(menu) ? campaign_rows::contains(menu,item,x,y) : -1;
}

extern "C" U32 campaign_pointer_pass(Byte* ctx,Byte* menu);
extern "C" U32 split_campaign_pointer(Byte* ctx,U32 click) {
    auto native=reinterpret_cast<U32(*)(Byte*)>(0x52E810);
    auto* menu=campaign_rows::active(ctx);
    if (!menu || !field<U32>(ctx,0x1c) || (field<U32>(menu,0x4c)&6)!=6 ||
        !field<Byte*>(menu,0) || !field<U32>(field<Byte*>(menu,0),0)) return native(ctx);
    auto& s=*reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    const float x=field<float>(ctx,0x10), y=field<float>(ctx,0x14);
    const bool stationary=s.campaignPointerMenu==menu && s.campaignX==x && s.campaignY==y;
    if (!click && stationary) return 1;
    s.campaignPointerMenu=menu;
    s.campaignX=x;
    s.campaignY=y;
    // 623A42 normally discards mouse focus after 200 ms. A fresh pointer
    // sample or an actual click must still select the row under the tip.
    // Let IW5 handle disabled items, hover scripts, focus and the cursor.
    campaign_pointer_pass(ctx,menu);
    return 1;
}

extern "C" void split_draw_pointer(U32 placement,float x,float y,float w,float h,
                                   U32 horizontal,U32 vertical,U32 color,U32 material) {
    if (campaign_rows::active(reinterpret_cast<Byte*>(contextAddress))) {
        // The first opaque tip in the installed 64x64 cursor is texel
        // (30,30). Place that texel centre on the native logical point.
        x+=w*(1.5f/64.f);
        y+=h*(1.5f/64.f);
    }
    reinterpret_cast<void(*)(U32,float,float,float,float,U32,U32,U32,U32)>(0x4D48F0)(
        placement,x,y,w,h,horizontal,vertical,color,material);
}

namespace menu_rows {
bool sidebar(const char* id) {
    return id && (startsWith(id,"OPTIONS_LIST_") || startsWith(id,"CAMPAIGN_BUTTON_LIST_") ||
        startsWith(id,"SPECOPS_BUTTON_LIST_") || textEquals(id,"mw3_language_link"));
}

// Use the evaluated caption, not the template's client rect. In particular
// the SO expressions can already have applied the 4/3-unit baseline offset.
float top(const Byte* parent,const Byte* item,const char* id) {
    const auto& hit=field<Rect>(item,4);
    const U32 gap=startsWith(id,"SPECOPS_BUTTON_LIST_") ? 3 : 1;
    const auto n=field<U32>(parent,menuItemCount);
    auto** list=field<Byte**>(parent,menuItems);
    if (list && n<=640) for (U32 i=0;i+gap<n;++i) {
        if (list[i]!=item || !list[i+gap]) continue;
        const auto& caption=field<Rect>(list[i+gap],4);
        if (caption.height>19 && caption.height<=20 && caption.horizontal==hit.horizontal &&
            caption.vertical==hit.vertical && __builtin_fabsf(caption.y-hit.y)<2.f)
            return caption.y;
        break;
    }
    return hit.y-4.f/3.f;
}
}

// The stock bar, shadow and controller prompt are separate decorative items.
// The scripted row number can still refer to the slot before insertion.
// Resolve the focused button after IW5 evaluates the frame's expressions,
// immediately before painting. Never change the button, cursor or script.
extern "C" void split_sync_highlight(Byte* visual,U32 placement) {
    auto& r=field<Rect>(visual,4);
    const bool wide=r.width>325 && r.width<326 && r.x<-87 && r.x>-89;
    const bool shadow=wide && r.height>8 && r.height<9;
    const bool prompt=r.x>=212 && r.x<=214 && r.width>21 && r.width<22 &&
        r.height>=16 && r.height<=17;
    if (!(shadow || prompt || (wide && r.height>17 && r.height<18))) return;
    auto* parent=field<Byte*>(visual,itemParent);
    auto* menu=parent ? field<const char*>(parent,4) : nullptr;
    if (!menu || !(textEquals(menu,"main_campaign") || textEquals(menu,"main_specops") ||
        startsWith(menu,"pc_options_") || textEquals(menu,"mw3_languages"))) return;
    const auto n=field<U32>(parent,menuItemCount);
    auto** list=field<Byte**>(parent,menuItems);
    if (!list || n>640) return;
    if (campaign_rows::campaign(parent)) {
        auto& s=*reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
        if (placement==campaign_rows::primary || placement==campaign_rows::fullscreen) {
            s.campaignPlacement=placement;
            s.campaignPaintMenu=parent;
        }
        // IW5 records the selected item at +68. Use it first if two
        // windows still have focus flags during the transition.
        const auto* data=field<const Byte*>(parent,0);
        const U32 cursor=data ? field<U32>(data,0x68) : n;
        for (U32 i=0;i<=n;++i) {
            const U32 k=i ? i-1 : cursor;
            if (k>=n || !list[k] || (field<U32>(list[k],0x48)&6)!=6) continue;
            Rect row;
            if (campaign_rows::layout(parent,list[k],row)) {
                r.y=row.y+campaign_rows::gutter+(shadow ? campaign_rows::barHeight : 0.f);
                return;
            }
        }
        return;
    }
    for (U32 i=0;i<n;++i) {
        auto* item=list[i];
        if (!item || field<U32>(item,itemType)!=1 || (field<U32>(item,0x48)&6)!=6) continue;
        auto* id=field<const char*>(item,0);
        if (!menu_rows::sidebar(id)) continue;
        const auto& hit=field<Rect>(item,4);
        if (hit.height==20 && hit.horizontal==r.horizontal && hit.vertical==r.vertical)
            r.y=menu_rows::top(parent,item,id)+(shadow ? 56.f/3.f : 4.f/3.f);
        return;
    }
}

extern "C" const Rect* split_hit_rect(const Rect* rect,Rect* local) {
    const auto* item=reinterpret_cast<const Byte*>(rect)-4;
    if (field<U32>(item,itemType)!=1) return rect;
    const auto* parent=field<const Byte*>(item,itemParent);
    const auto* menu=parent ? field<const char*>(parent,4) : nullptr;
    if (!menu) return rect;
    const bool custom=startsWith(menu,"mw3_so_") || startsWith(menu,"mw3_cp_");
    const auto* id=field<const char*>(item,0);
    if (rect->height!=20 && !(custom && rect->height==88)) return rect;
    const bool sidebar=!custom && menu_rows::sidebar(id);
    if (!custom && !sidebar && (!id || !startsWith(id,"mw3_language_"))) return rect;
    *local=*rect;
    if (sidebar) local->y=menu_rows::top(parent,item,id);
    // The native rectangle test includes both endpoints. One shared edge
    // belongs to the following row for mouse move, button down and release.
    local->height-=.0001f;
    return local;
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
    field<Rect>(item,0xa4)={}; // Text bounds still refer to the source row.
    return true;
}

bool updateFocus(MenuStorage& storage, Byte* item, U32 oldRow, bool splitButton = false,
                 const char* from=soloButtonName,const char* to=newButtonName) {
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
            if (token.type != 2 || !textEquals(reinterpret_cast<const char*>(token.data), from)) {
                return false;
            }
            token.data = reinterpret_cast<U32>(to);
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
    field<Rect>(item,0xa4)={};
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
    field<U32>(item,0x48)&=~3u;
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
    field<U32>(data,0x68)=~0u;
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
    field<U32>(data,0x68)=~0u;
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
        field<U32>(item,0x48)&=~3u;
        field<Rect>(item,0xa4)={};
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

// X opens an optional picker over the current registration. No full-screen
// profile manager or mandatory profile confirmation on entry to Special Ops.
Byte* buildHostPicker(MenuStorage& s,const Byte* source) {
    const auto* use=appendScript(s,actUseScript);
    const auto* next=appendScript(s,actNextScript);
    const auto* options=appendScript(s,"\"open\" \"mw3_so_options\" ; ");
    const auto* create=appendScript(s,actNewScript);
    const auto* erase=appendScript(s,actDelScript);
    if (!use || !next || !options || !create || !erase) return nullptr;
    auto* host=cloneTextPanel(s,source,"mw3_so_host",tr("CHANGE PROFILE"),tr("Use"),tr("Change"),use,next,s.closePanel);
    s.profileOptions=cloneTextPanel(s,source,"mw3_so_options",tr("LOCAL PROFILES"),
        tr("Create profile"),tr("Delete profile"),create,erase,s.closePanel);
    if (!host || !s.profileOptions) return nullptr;
    auto** items=field<Byte**>(host,menuItems);
    auto** edit=field<Byte**>(s.profileOptions,menuItems);
    const auto* original=field<const Byte* const*>(source,menuItems);
    for (U32 i=14;i<16;++i) {
        if (!original[i]) return nullptr;
        items[i]=reserve<Byte>(s,itemSize);
        if (!items[i]) return nullptr;
        copyBytes(items[i],original[i],itemSize);
        field<Byte*>(items[i],itemParent)=host;
    }
    field<const HandlerSet*>(items[14],itemAction)=options;
    if (!setLabel(s,items[15],tr("Profile options"))) return nullptr;
    field<U32>(host,menuItemCount)=16;
    auto token=[](Byte* item) { return const_cast<Token*>(field<const Statement*>(item,itemTextExpression)->tokens)+1; };
    s.profDisp={token(items[9]),token(items[11]),token(items[13]),token(edit[11]),token(edit[13])};
    refreshProfileLabels(s);
    return host;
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
        const bool registration = textEquals(field<const char*>(menu,4),"mw3_so_join");
        Rect rect = field<Rect>(source, 4);
        rect.x = left + part.x;
        rect.y = top + part.y;
        if (registration) {
            if (part.barracksItem<=104) rect.width+=40;
            if (part.barracksItem>=117) { rect.x+=46; rect.y-=16; }
        }
        rect.horizontal = 2;
        rect.vertical = 2;
        auto* item = placeVisual(storage, menu, source, rect);
        if (!item) return false;

        if (guest && part.expressionOffset) {
            if (part.expressionOffset==itemTextExpression) {
                field<const Statement*>(item,itemTextExpression)=field<const Statement*>(labelTemplate,itemTextExpression);
                const char* value=part.barracksItem==110 ? tr("Rookie") :
                    part.barracksItem==111 ? storage.guestNameText : storage.rankText;
                auto* token=setLabel(storage,item,value);
                if (!token) return false;
                if (part.barracksItem==111) {
                    field<float>(item,0x54)=0.80f;
                    field<float>(item,0x58)=0.34f;
                    storage.guestName=token;
                }
                if (part.barracksItem==118) storage.guestRank=token;
            } else {
                field<const Byte*>(item,itemMaterial)=nullptr;
                field<const Statement*>(item,itemMaterialExpression)=field<const Statement*>(rootItems[74],itemMaterialExpression);
                const char* material=part.barracksItem==105 ? "cardicon_default" :
                    part.barracksItem==117 ? "rank_so_pvt1" : "iw5_cardtitle_camo_classic";
                auto* token=setLabel(storage,item,material,itemMaterialExpression);
                if (!token) return false;
                if (part.barracksItem==117 && registration) storage.guestBadge=token;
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

bool twoLocalClients();
#include "split_pad_icons.hpp"
#include "split_language_font.hpp"
#include "split_menu_prompts.hpp"
bool menuHasFocus(const MenuStorage&);
#include "split_identity.hpp"
#include "split_signin.hpp"
#include "split_operation_room.hpp"
#include "split_mode_select.hpp"
#include "split_menu_pulse.hpp"
#include "split_campaign_menu.hpp"

GuestDisplay arrangeSignIn(MenuStorage& storage, Byte* menu, const Byte* const* rootItems,
                           const Byte* barracks) {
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

    return buildRegistration(storage,menu,rootItems,cardItems);
}

void refreshGuestDisplay(MenuStorage& s) {
    const auto& d=s.joinGuest;
    const bool joined=s.joinedPad!=0;
    const bool saved=joined && s.guestId;
    auto** list=saved ? s.registeredItems : joined ? d.joinedItems : d.waitingItems;
    const U32 count=saved ? s.registeredCount : joined ? d.joinedCount : d.waitingCount;
    auto** old=field<Byte**>(d.menu,menuItems);
    if (list!=old) {
        // The three registration lists share some buttons but have different
        // indices. Only carry a focused action that exists in the new list.
        Byte* keep=nullptr;
        for (U32 i=0;old && i<field<U32>(d.menu,menuItemCount);i++) {
            if (field<U32>(old[i],0x48)&2u) keep=old[i];
            field<U32>(old[i],0x48)&=~3u;
        }
        auto& cursor=field<U32>(field<Byte*>(d.menu,0),0x68);
        cursor=~0u;
        for (U32 i=0;i<count;i++) {
            field<U32>(list[i],0x48)&=~3u;
            if (list[i]==keep && (joined || keep!=s.joinContinue)) cursor=i;
        }
        if (cursor==~0u) {
            if (joined) cursor=textPanelFirstButton;
            else for (U32 i=0;i<count;++i)
                if (textEquals(field<const char*>(list[i],0),"join_guest")) { cursor=i; break; }
        }
        if (cursor<count) field<U32>(list[cursor],0x48)|=2u;
        field<Byte**>(d.menu,menuItems)=list;
        field<U32>(d.menu,menuItemCount)=count;
    }
    field<const HandlerSet*>(s.joinContinue,itemAction)=joined ? s.chooseMode : nullptr;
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

const HandlerSet* selectOperation(MenuStorage& storage, const char* name, bool survival, bool chaos) {
    char level[64];
    U32 length = 0;
    while (length < sizeof(level) - 1) {
        const char c = name[length];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) break;
        level[length++] = c;
    }
    if (length < 4 || name[length] != '"' || !startsWith(level, "so_")) return nullptr;
    level[length] = 0;
    auto* script = reserve<char>(storage, 512);
    if (!script) return nullptr;
    char* end = appendText(script, "\"play\" \"mouse_click\" ; \"setdvar\" \"solo_play\" 0 ; "
                                  "\"setdvar\" \"specialops\" 1 ; \"setdvar\" \"ui_online_coop\" 0 ; ");
    end = appendText(end, chaos ? "\"setdvar\" \"survival_chaos\" 1 ; " : "\"setdvar\" \"survival_chaos\" 0 ; ");
    end = appendText(end, survival ? "\"setdvar\" \"so_survival\" 1 ; " : "\"setdvar\" \"so_survival\" 0 ; ");
    end = appendText(end, "\"setdvar\" \"ui_load_so_level\" \"");
    end = appendText(end, level);
    end = appendText(end, "\" ; \"setdvar\" \"coop_mapName\" \"");
    end = appendText(end, level);
    end = appendText(end, chaos ? "\" ; \"close\" \"mw3_so_chaos\" ; \"open\" \"mw3_so_survival_setup\" ; " : survival
        ? "\" ; \"close\" \"mw3_so_survival\" ; \"open\" \"mw3_so_survival_setup\" ; "
        : "\" ; \"close\" \"mw3_so_missions\" ; \"open\" \"mw3_so_mission_setup\" ; ");
    *end = 0;
    return appendScript(storage, script);
}

Byte* cloneMapPanel(MenuStorage& storage, const Byte* source, const HandlerSet* escape, bool survival,
                    bool dlc=false,bool chaos=false) {
    const U32 expected=chaos ? 76 : dlc ? (survival ? 59 : 65) : (survival ? 131 : 201);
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
    field<const char*>(menu,4)=chaos ? "mw3_so_chaos" : dlc ?
        (survival ? "mw3_so_dlc_survival" : "mw3_so_dlc_missions") :
        (survival ? "mw3_so_survival" : "mw3_so_missions");
    field<Byte*>(menu, 0) = data;
    field<U32>(data,0x68)=~0u;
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
    const auto* entry=appendScript(storage,chaos ?
        "\"setdvar\" \"survival_chaos\" 1 ; \"setdvar\" \"so_survival\" 1 ; " :
        "\"setdvar\" \"survival_chaos\" 0 ; ",localOpen);
    if (!entry) return nullptr;
    field<const HandlerSet*>(data, menuOnOpen) = entry;

    U32 mapActions = 0;
    for (U32 i = 0; i < expected; ++i) {
        if (!sourceItems[i]) return nullptr;
        auto* row = reserve<Byte>(storage, itemSize);
        if (!row) return nullptr;
        copyBytes(row, sourceItems[i], itemSize);
        field<U32>(row,0x48)&=~3u;
        field<Rect>(row,0xa4)={};
        field<Byte*>(row, itemParent) = menu;
        if (dlc && i==34 && !operation_room::dlcList(storage,row,!survival)) return nullptr;
        const auto* original = field<const HandlerSet*>(row, itemAction);
        if (const auto* level = findLevel(original)) {
            const auto* action = selectOperation(storage,level,survival,chaos);
            if (!action) return nullptr;
            field<const HandlerSet*>(row, itemAction) = action;
            ++mapActions;
        } else if (original && i >= (survival ? 105u : 175u) && i != (survival ? 119u : 186u)) {
            field<const HandlerSet*>(row, itemAction) = nullptr;
        }
        items[i] = row;
    }
    return mapActions==(dlc ? 0u : chaos ? 4u : survival ? 16u : 48u) ? menu : nullptr;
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
    if (count>640-28) return false;
    storage.front=reserve<operation_room::State>(storage);
    storage.prompts=reserve<prompts::State>(storage);
    if (!storage.front || !storage.prompts) return false;
    *storage.prompts={};
    auto& ui=*storage.front;
    ui={};
    const Byte *packs[2]{},*dlc[2]{},*chaos=nullptr;
    auto** menus = reinterpret_cast<Byte**>(context + menuList);
    const Byte* source = nullptr;
    const Byte* textSource = nullptr;
    const Byte* survivalSource = nullptr;
    const Byte* missionSource = nullptr;
    const Byte* barracks = nullptr;
    const Byte* nativeRoom = nullptr;
    for (U32 i = 0; i < count; ++i) {
        if (!menus[i]) continue;
        const auto* name = field<const char*>(menus[i], 4);
        if (textEquals(name,"popup_modechoice_simple_dlc")) source=menus[i];
        if (textEquals(name,"popup_choose_content_survival_simple")) packs[0]=menus[i];
        if (textEquals(name,"popup_choose_content_mission_simple")) packs[1]=menus[i];
        if (textEquals(name,"popmenu_specops_survival_dlc")) dlc[0]=menus[i];
        if (textEquals(name,"popmenu_specops_mission_dlc")) dlc[1]=menus[i];
        if (textEquals(name,"popmenu_specops_chaos")) chaos=menus[i];
        if (textEquals(name, "popmenu_specialops_difficulty")) textSource = menus[i];
        if (textEquals(name, "popmenu_specops_survival")) survivalSource = menus[i];
        if (textEquals(name, "popmenu_specops_mission")) missionSource = menus[i];
        if (textEquals(name, "specops_barracks")) barracks = menus[i];
        if (textEquals(name, "coop_lobby")) nativeRoom=menus[i];
    }
    if (!source || !textSource) return false;

    const NativeSaves saves = findNativeSaves();
    storage.nativeSaveCount = saves.accounts;
    const auto* leaveJoin = appendScript(storage, returnFromJoin);
    const auto* backToJoin = appendScript(storage, returnToJoin);
    const auto* backToModes = appendScript(storage, returnToModes);
    const auto* backToSurvival = appendScript(storage, returnToSurvival);
    const auto* backToMissions = appendScript(storage, returnToMissions);
    const auto* modeAction = appendScript(storage, openModes);
    const auto* rootItems = field<const Byte* const*>(root, menuItems);

    if (!buildRegistrationActions(storage,textSource)) return false;
    auto* profile = buildHostPicker(storage,textSource);
    auto* join = cloneTextPanel(storage, textSource, "mw3_so_join", tr("LOCAL PLAYERS"),
                           tr("CONTINUE"), tr("BACK TO SPECIAL OPS"), nullptr, leaveJoin, leaveJoin);
    const GuestDisplay joinGuest = join ? arrangeSignIn(storage,join,rootItems,barracks) : GuestDisplay{};
    if (!joinGuest.menu || !nativeRoom || field<U32>(nativeRoom,menuItemCount)!=189) return false;
    auto* modes=operation_room::modes(storage,source,nativeRoom,textSource,barracks,rootItems,backToJoin);
    for (U32 i=0;i<2;++i) {
        ui.packs[i]=operation_room::pack(storage,packs[i],textSource,barracks,i!=0);
        ui.dlc[i]=cloneMapPanel(storage,dlc[i],backToModes,i==0,true);
        if (!ui.packs[i] || !ui.dlc[i]) {storage.status=0x310+i;return false;}
    }
    ui.chaos=cloneMapPanel(storage,chaos,backToModes,true,false,true);
    ui.back[0]=backToSurvival;
    ui.back[1]=backToMissions;
    ui.back[2]=appendScript(storage,"\"close\" \"self\" ; \"open\" \"mw3_so_dlc_survival\" ; ");
    ui.back[3]=appendScript(storage,"\"close\" \"self\" ; \"open\" \"mw3_so_dlc_missions\" ; ");
    ui.back[4]=appendScript(storage,"\"close\" \"self\" ; \"open\" \"mw3_so_chaos\" ; ");
    if (!ui.chaos || !ui.back[2] || !ui.back[3] || !ui.back[4]) {storage.status=0x312;return false;}
    auto* survival = cloneMapPanel(storage, survivalSource, backToModes, true);
    auto* missions = cloneMapPanel(storage, missionSource, backToModes, false);
    if (!operation_room::mapControls(storage,survival,false,textSource,nativeRoom,barracks,backToModes) ||
        !operation_room::mapControls(storage,missions,true,textSource,nativeRoom,barracks,backToModes)) {
        storage.status=0x313;
        return false;
    }
    auto* survivalSetup=operation_room::build(storage,textSource,nativeRoom,barracks,rootItems,backToSurvival,true);
    auto* missionSetup=operation_room::build(storage,textSource,nativeRoom,barracks,rootItems,backToMissions,false);

    auto* sUse = createSentinelMenu(storage, textSource, "mw3_so_prof_use");
    auto* sNext = createSentinelMenu(storage, textSource, "mw3_so_prof_next");
    auto* sNew = createSentinelMenu(storage, textSource, "mw3_so_prof_new");
    auto* sDel = createSentinelMenu(storage, textSource, "mw3_so_prof_del");
    auto* sSolo = createSentinelMenu(storage, textSource, "mw3_so_mode_solo");

    if (!profile || !joinGuest.menu || !modes || !survival || !missions || !survivalSetup ||
            !missionSetup || !modeAction || !sUse || !sNext || !sNew || !sDel || !sSolo) {
        storage.status = 0x309;
        return false;
    }
    storage.joinGuest=joinGuest;
    storage.joinContinue=joinGuest.joinedItems[textPanelFirstButton];
    storage.chooseMode=modeAction;
    storage.soNext=modeAction;
    storage.soBack=leaveJoin;
    if (!campaign_menu::build(storage,textSource)) { storage.status=0x315; return false; }
    storage.profile=profile;
    storage.join=join;
    storage.modes = modes;
    storage.survival = survival;
    storage.missions = missions;
    storage.survivalSetup = survivalSetup;
    storage.missionSetup = missionSetup;
    if (!menu_pulse::prepare(storage,source)) { storage.status=0x314; return false; }
    storage.actProfUse = sUse;
    storage.actProfNext = sNext;
    storage.actProfNew = sNew;
    storage.actProfDel = sDel;
    storage.actModeSolo = sSolo;

    menus[count] = profile;
    menus[count + 1] = join;
    menus[count + 2] = storage.profileOptions;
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
    menus[count + 13] = storage.guestSelect;
    menus[count + 14] = storage.devicePanel;
    for (U32 i=0;i<3;++i) menus[count+15+i]=storage.joinEvent[i];
    menus[count+18]=storage.guestDevicePanel;
    for (U32 i=0;i<2;++i) {
        menus[count+19+i]=ui.packs[i];
        menus[count+21+i]=ui.dlc[i];
    }
    menus[count+23]=ui.chaos;
    menus[count+24]=storage.campaignMission;
    menus[count+25]=identity::panel().soldier;
    menus[count+26]=identity::panel().editor;
    menus[count+27]=identity::panel().accept;
    field<U32>(context,menuListCount)=count+28;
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

#ifdef GUEST_INPUT_ADDRESS
namespace {
bool twoLocalClients() {
    return *reinterpret_cast<const U32*>(0x9310F0) == 2 &&
           !*reinterpret_cast<const Byte*>(0xA98AAC) &&
           *reinterpret_cast<const U32*>(P1_KEYCATCHERS_ADDRESS + 0x188 + 8) == 6 &&
           *reinterpret_cast<const U32*>(0x1E02B0C) == 4;
}
#include "split_armory.hpp"
#include "split_pause.hpp"
#include "split_guest_profile.hpp"
#include "split_hud_bindings.hpp"
#include "split_compass.hpp"
#include "split_prompt_text.hpp"
#include "split_pad_controls.hpp"
#include "split_language_options.hpp"
#include "split_text_layout.hpp"
#include "split_stock_prompt.hpp"
void sendMenuReply(U32 seat, const char* reply) {
    reinterpret_cast<void(*)(U32,const char*)>(0x428A70)(seat,reply);
}
void rejectMenu(U32 seat, U32 index) {
    const char* reply = reinterpret_cast<const char*(*)(const char*,...)>(0x4C1C80)("mr %i bad",index);
    sendMenuReply(seat,reply);
}

// Publish only visible stores. A real pause menu takes priority over both.
void syncArmory(const Byte* context,U32 count) {
    U32 mask=0;
    if (twoLocalClients() && count<=16) {
        if (armory::state().active) mask=2;
        for (U32 n=count;n;--n) {
            const auto* window=field<const Byte*>(context,menuStack+(n-1)*4);
            if (!window || !(field<U32>(window,0x4c)&4)) continue;
            if (armory::isShop(field<const char*>(window,4))) { mask|=1; break; }
            if ((field<U32>(window,0x4c)&2) && armory::mode()!=9) { mask=0; break; }
        }
    }
    armory::publish(mask);
}
}

extern "C" U32 split_hit_placement(U32 client) {
#if INPUT_HUD
    // UI events enter PC slot zero for both players. The bound registry,
    // not the controller type or last rendered view, identifies the shop.
    const U32 mask=local_menu::owner();
    const U32 seat=armory::state().bound ? 1 : 0;
    if ((mask & (1u<<seat)) && twoLocalClients())
        return reinterpret_cast<U32(*)(U32)>(INPUT_HUD)(5+seat);
#endif
    return reinterpret_cast<U32(*)(U32)>(0x47A4B0)(client);
}
// Both HUD passes use PC slot zero. Its global menu flag and open count
// describe P1 even while P2 is playing or browsing a separate store.
static bool privateMenuVisible(U32& visible) {
    const U32 tag=local_menu::owner(),scope=armory::view();
    if (!tag || scope<1 || scope>2 || !twoLocalClients()) return false;
    visible=(tag>>(scope-1))&1;
    return true;
}
extern "C" U32 split_draw_menu_for_view(U32 client,U32 mask) {
    U32 visible;
    if (mask==0x10 && privateMenuVisible(visible)) return visible;
    return reinterpret_cast<U32(*)(U32,U32)>(0x416150)(client,mask);
}
extern "C" U32 split_hide_script_hud(U32 client) {
    U32 visible;
    if (privateMenuVisible(visible)) return visible;
    return reinterpret_cast<U32(*)(U32)>(0x427050)(client);
}
extern "C" void split_paint_armory(U32 client) {
    const bool guest=armory::view()==2 && (local_menu::owner()&2);
    if (guest && !armory::valid()) return;
    armory::Binding bind(guest);
    auto& pause=local_pause::state();
    const bool paintingPause=pause.seat && !guest && !local_menu::owner();
    if (paintingPause) ++pause.painting;
    // Both native paint sites resolve to this same function (4B6640 is a thunk).
    reinterpret_cast<void(*)(U32)>(0x478540)(client);
    if (paintingPause) --pause.painting;
}
extern "C" U32 split_open_menu(U32 seat,const char* name,U32 cursor,U32 popup) {
    auto& s=*reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    const auto open=reinterpret_cast<U32(*)(U32,const char*,U32)>(0x414B50);
    const bool shop=armory::isShop(name),local=twoLocalClients();
    if (!local || (!popup && !shop) || seat!=1) {
        const U32 ok=popup ? open(seat,name,cursor) :
            reinterpret_cast<U32(*)(U32,const char*)>(0x488FB0)(seat,name);
        if (ok && !seat && local && shop) armory::publish(local_menu::owner()|1);
        return ok;
    }
    U32 index=0;
    while (index<32 && !textEquals(name,reinterpret_cast<const char*(*)(U32)>(0x44AD10)(0xE9F+index))) ++index;
    const auto* requested=reinterpret_cast<const Byte*(*)(U32,const char*)>(0x486990)(contextAddress,name);
    auto& a=armory::state();
    if (index==32 || !requested || (shop && ((!a.active && s.guestModal) ||
        (!a.active && armory::mode()==6) || !armory::prepare(requested))) ||
        (!shop && (a.active || (!s.guestModal && reinterpret_cast<void*(*)(U32)>(0x547980)(contextAddress))))) {
        rejectMenu(1,index);
        return 1;
    }
    const U32 old=s.guestModal;
    s.guestModal=index+1;
    U32 ok;
    {
        armory::Binding bind(shop);
        ok=open(0,name,cursor);
    }
    if (!ok) {
        s.guestModal=old;
        rejectMenu(1,index);
    } else {
        s.guestReplied=0;
        if (shop) {
            a.active=index+1;
            armory::publish(local_menu::owner()|2);
        }
    }
    return 1;
}

extern "C" void split_close_menu(U32 seat,U32 arg,U32 popup) {
    auto& s=*reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    if (twoLocalClients() && (popup || armory::isShop(reinterpret_cast<const char*>(arg)))) {
        if (seat==1) {
            if (!s.guestModal) return;
            const bool shop=armory::state().active!=0;
            if (!shop || armory::valid()) {
                armory::Binding bind(shop);
                reinterpret_cast<void(*)(U32,U32)>(0x52BF60)(0,1);
            }
            armory::retire();
            s.guestModal=0;
            return;
        }
        if (s.guestModal && !armory::state().active) return;
        armory::publish(local_menu::owner()&2);
    }
    reinterpret_cast<void(*)(U32,U32)>(popup ? 0x52BF60 : 0x4AB920)(seat,arg);
}

// Snapshot transport acknowledges and reuses this string buffer as soon as
// 4DDAD5 returns. Preserve guest UI requests for the next UI frame.
static U32 guestMenuCommand(const char* text) {
    U32 kind;
    if (startsWith(text,"popupopen ")) { kind=1; text+=10; }
    else if (startsWith(text,"openmenu ")) { kind=2; text+=9; }
    else if (textEquals(text,"popupclose")) return 3u<<8;
    else if (startsWith(text,"closemenu ")) { kind=4; text+=10; }
    else return 0;
    U32 index=0;
    if (*text<'0' || *text>'9') return 0;
    do { index=index*10+(*text++-'0'); if (index>=32) return 0; } while (*text>='0' && *text<='9');
    const char* name=reinterpret_cast<const char*(*)(U32)>(0x44AD10)(0xE9F+index);
    if (kind==2 && textEquals(name,"surhud_display")) return 5u<<8;
    if ((kind==2 || kind==4) && !startsWith(name,"survival_armory_")) return 0;
    return (kind<<8) | index | ((*text==' ' && text[1]) ? 0u : 0x80u);
}

extern "C" void split_receive_ui(U32 seat, const U32* packet) {
    const U32 received = *reinterpret_cast<const volatile U32*>(GUEST_RECEIVED_SEQUENCE);
    reinterpret_cast<void(*)(U32,const U32*)>(0x4B4FF0)(seat,packet);
    const U32 batch = packet[1]-packet[2];
    const U32 fresh = packet[1]-received;
    if (seat!=1 || !twoLocalClients() || !fresh || fresh>0x7fffffffu ||
        packet[0]>0x1400 || batch>128) return;
    // The server can repeat an acknowledged command in a later snapshot.
    const U32 count = fresh < batch ? fresh : batch;
    auto& s=*reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    bool guestStatsChanged=false;
    for (U32 i=0;i<count;++i) {
        const auto off=packet[0x140C/4+((packet[1]-count+1+i)&127)];
        if (off>=packet[0]) continue;
        const char* text=reinterpret_cast<const char*>(packet+3)+off;
        U32 length=0;
        while (length<packet[0]-off && text[length]) ++length;
        if (length==packet[0]-off) continue;
        if (startsWith(text,"N ")) { guestStatsChanged=true; continue; }
        const U32 cmd=guestMenuCommand(text);
        if (!cmd) continue;
        const U32 n=__atomic_load_n(&s.postedMenu,__ATOMIC_RELAXED);
        if (n-__atomic_load_n(&s.readMenu,__ATOMIC_ACQUIRE)>=128) continue;
        s.guestMenuCommands[n&127]=cmd;
        __atomic_store_n(&s.postedMenu,n+1,__ATOMIC_RELEASE);
    }
    if (guestStatsChanged) captureGuestProfile();
}

extern "C" void split_dispatch_ui(U32 seat,const char* text) {
    // 56BE10 resolves every controller to zero on PC. Guest stat deltas
    // already belong to server[1] and must never dirty the host account.
    if (seat==1 && !*reinterpret_cast<const Byte*>(0xA98AAC) &&
        *reinterpret_cast<const U32*>(0x9310F0)==2 && startsWith(text,"N ")) return;
    if (seat==1 && twoLocalClients() && guestMenuCommand(text)) return;
    reinterpret_cast<void(*)(U32,const char*)>(0x56D4F0)(seat,text);
}

static void pollGuestMenus(MenuStorage& s) {
    U32 read=__atomic_load_n(&s.readMenu,__ATOMIC_RELAXED);
    const U32 end=__atomic_load_n(&s.postedMenu,__ATOMIC_ACQUIRE);
    if (twoLocalClients()) {
        for (;read!=end;++read) {
            const U32 cmd=s.guestMenuCommands[read&127], kind=cmd>>8;
            if (kind==5) { guest_profile::displayEvent(); continue; }
            if (kind==3) { split_close_menu(1,1,1); continue; }
            const char* name=reinterpret_cast<const char*(*)(U32)>(0x44AD10)(0xE9F+(cmd&31));
            if (kind==4) {
                if (s.guestModal==(cmd&31)+1) split_close_menu(1,reinterpret_cast<U32>(name),0);
            } else if (name) split_open_menu(1,name,(cmd>>7)&1,kind==1);
        }
    }
    __atomic_store_n(&s.readMenu,end,__ATOMIC_RELEASE);
}

extern "C" void split_menu_response(U32 seat, const char* text) {
    auto& s = *reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
    const auto& shop=armory::state();
    const bool guest=seat==1 || shop.bound || (s.guestModal && !shop.active);
    if (guest && twoLocalClients() && startsWith(text,"cmd mr ")) {
        // The native Cbuf strips the command prefix and newline before forwarding.
        char reply[64];
        U32 n = 0;
        text += 4;
        while (text[n] && text[n]!='\n' && n+1<sizeof(reply)) { reply[n]=text[n]; ++n; }
        reply[n]=0;
        sendMenuReply(1,reply);
        s.guestReplied=1;
        return;
    }
    reinterpret_cast<void(*)(U32,const char*)>(0x457C90)(seat,text);
}
#endif

namespace {
bool onStack(const Byte* menu) {
    const auto* ui=reinterpret_cast<const Byte*>(contextAddress);
    const auto n=field<U32>(ui,menuStackCount);
    for (U32 i=0;i<n && i<16;++i)
        if (field<const Byte*>(ui,menuStack+4*i)==menu) return true;
    return false;
}
void refreshGuestCard(MenuStorage& s) {
    const char* label=tr("GUEST 2");
    U32 id=0;
    for (U32 i=0;i<s.profDb.count && s.profLoaded;++i) {
        if (s.profDb.entries[i].id!=s.guestId) continue;
        id=s.guestId;
        label=s.profDb.entries[i].name;
    }
    s.guestId=id;
    auto person=identity::lookup(id);
    if (person.name[0]) label=person.name;
    auto& current=local_menu::personal();
    current.body=person.body;
    appendText(current.alias,label);
    appendText(s.guestNameText,label);
    appendText(s.rankText,"1");
    const char* badge="rank_so_pvt1";
#ifdef GUEST_INPUT_ADDRESS
    const U32 xp=guest_profile::previewXp(id,s.guestPreview);
    // 6158BC loads the native table. 42D694 indexes 8-byte cells.
    struct Table { const char* name; U32 cols,rows; const char** cells; };
    const Table* table=nullptr;
    reinterpret_cast<void(*)(const char*,const Table**)>(0x50BD10)("sp/rankTable.csv",&table);
    if (table && table->cells && table->cols>=15 && table->cols<128 && table->rows<512) {
        for (U32 i=0;i<table->rows;++i) {
            auto row=table->cells+i*table->cols*2;
            const char* cost=row[4];
            if (!cost || *cost<'0' || *cost>'9' || !startsWith(row[12],"rank_so_")) continue;
            U32 threshold=0;
            while (*cost>='0' && *cost<='9') threshold=10*threshold+*cost++-'0';
            if (threshold>xp || !row[28] || !row[28][0]) continue;
            badge=row[12];
            U32 rank=0;
            for (auto p=row[28];*p>='0' && *p<='9' && rank<1000;++p) rank=10*rank+*p-'0';
            if (rank) appendUint(s.rankText,rank);
        }
    }
#else
    (void)id;
#endif
    s.guestBadge->data=reinterpret_cast<U32>(badge);
    for (auto* token:s.front->ranks) if (token) token->data=s.guestBadge->data;
}
}

extern "C" void prepare_specops_menu(void* context, Byte* menu) {
    if (reinterpret_cast<U32>(context) != contextAddress || !menu) return;
#ifdef GUEST_INPUT_ADDRESS
    if (textEquals(field<const char*>(menu,4),"pausedmenu")) local_pause::begin();
#endif
    auto& storage = *reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);

    languages::initialize();
    // Handle instant sentinel callbacks first
    const char* mname = field<const char*>(menu, 4);
#ifdef GUEST_INPUT_ADDRESS
    bool controls=pad_controls::prepare(static_cast<Byte*>(context),menu,mname);
    if (languages::prepare(static_cast<Byte*>(context),menu,mname) || controls) return;
#endif
    if (textEquals(mname,"main_selection") || textEquals(mname,"main_specops") ||
        textEquals(mname,"main_campaign")) {
        campaign_menu::route()=0;
        *reinterpret_cast<U32*>(CAMPAIGN_PLAYING)=0;
        storage.returningFromJoin=false;
        storage.splitSessionActive=storage.joinedPad=storage.pendingMapInput=0;
    }
    if (textEquals(mname,"main_campaign")) {
        storage.campaignPaintMenu=nullptr;
        storage.campaignPointerMenu=nullptr;
        auto* ctx=static_cast<Byte*>(context);
        const U32 count=field<U32>(ctx,menuListCount);
        if (count>640) return;
        for (U32 i=0;i<count;++i) {
            auto* root=field<Byte*>(ctx,menuList+4*i);
            if (!root || !textEquals(field<const char*>(root,4),"main_specops")) continue;
            // Register the shared screens without running any SO open handlers.
            if (field<const Byte* const*>(root,menuItems)!=storage.items)
                prepare_specops_menu(context,root);
            if (storage.status==4 && campaign_menu::install(storage,menu))
                campaign_menu::route()=campaign_menu::registration;
            break;
        }
        return;
    }
    if (storage.status == 4) {
        if (menu==storage.campaignMission && storage.joinedPad && campaign_menu::route()) {
            campaign_menu::route()=campaign_menu::mission;
            storage.pendingMapInput=1;
            return;
        }
        if (menu==storage.joinEvent[0] || menu==storage.joinEvent[1]) {
            if (onStack(storage.join)) storage.pendingJoin=menu==storage.joinEvent[0] ? 1u : 2u;
            return;
        }
        auto& panel=identity::panel();
        if (menu==storage.guestSelect || menu==storage.joinEvent[2]) {
            identity::choose(storage,menu!=storage.guestSelect);
            return;
        }
        if (menu==panel.soldier && onStack(panel.editor)) {
            panel.inputBody^=1;
            identity::caption();
            return;
        }
        if (menu==panel.editor) { identity::edit(storage,true); return; }
        if (menu==panel.accept && onStack(panel.editor)) {
            panel.draft.body=panel.inputBody;
            appendText(panel.draft.name,panel.input);
            identity::labels(storage);
            reinterpret_cast<void(*)(void*,const char*)>(0x5262A0)(context,"mw3_j2_name");
            return;
        }
        if (menu == storage.actProfUse) {
            if (onStack(storage.guestSelect)) {
                if (!identity::commit(storage)) {
                    appendText(storage.guestChoiceText,tr("Save failed - Retry"));
                    return;
                }
                refreshGuestCard(storage);
                refreshGuestDisplay(storage);
                reinterpret_cast<void(*)(void*,const char*)>(0x5262A0)(context,"mw3_so_guest");
                return;
            }
            applySelectedProfile(storage, static_cast<const Byte*>(context));
            if (onStack(storage.join)) refreshGuestCard(storage);
            return;
        }
        if (menu == storage.actProfNext) { cycleNextProfile(storage); return; }
        if (menu == storage.actProfNew)  { createNewProfile(storage); return; }
        if (menu == storage.actProfDel) {
            deleteSelectedProfile(storage);
            if (storage.joinedPad && storage.guestId && !identity::index(storage,storage.guestId))
                refreshGuestCard(storage);
            return;
        }
        if (menu == storage.actModeSolo) {
            // Explicitly clicked Solo Play -> completely disconnect Split Screen!
            storage.splitSessionActive = 0;
            storage.joinedPad = 0;
            return;
        }
    }

    if (menu == storage.profileOptions) {
        storage.deleteConfirmArmed=0;
        refreshProfileLabels(storage);
    }
    if (menu == storage.profile) {
        ++storage.profileOpens;
        storage.deleteConfirmArmed = 0;
        loadProfileDb(storage);
        syncActiveProfileMirror(storage);
        refreshProfileLabels(storage);
    }
    if (menu == storage.join) {
        storage.pendingJoin=0;
        storage.joinKeys=~0u;
        ++storage.joinOpens;
        const bool campaign=campaign_menu::route()!=0;
        if (campaign) campaign_menu::route()=campaign_menu::registration;
        campaign_menu::bind(storage,campaign);
        storage.splitSessionActive = !campaign;
        storage.pendingMapInput=0;
        if (!storage.returningFromJoin) {
#ifdef GUEST_INPUT_ADDRESS
            local_menu::desktop()={};
            // A physical click or Enter can open the screen before the next
            // frame samples the cursor. Queued controller keys do not set VKs.
            const bool pcConfirm=storage.getKeyState &&
                (storage.getKeyState(1)<0 || storage.getKeyState(13)<0);
            const auto active=*reinterpret_cast<const U32*>(HOST_PAD_ACTIVE);
            if (!pcConfirm && active && active==*reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS+56))
                local_menu::desktop().host=active;
            else if (storage.prompts) {
                storage.prompts->host=0;
                *reinterpret_cast<U32*>(HOST_PAD_ACTIVE)=0;
            }
#endif
            storage.guestId=0;
            storage.joinedPad = 0;
            storage.sampledMask = 0;
            storage.keyStateMask = 3u;
            refreshGuestDisplay(storage);
        }
        storage.returningFromJoin = true;
        refreshGuestDisplay(storage);
    }
    if (storage.status==4 && storage.front) {
        auto& ui=*storage.front;
        if (menu==storage.survival) ui.origin=0;
        if (menu==storage.missions) ui.origin=1;
        if (menu==ui.dlc[0]) ui.origin=2;
        if (menu==ui.dlc[1]) ui.origin=3;
        if (menu==ui.chaos) ui.origin=4;
        if (menu==storage.survivalSetup || menu==storage.missionSetup)
        {
            const auto* back=ui.back[ui.origin];
            field<const HandlerSet*>(field<Byte*>(menu,0),menuOnEscape)=back;
            field<const HandlerSet*>(ui.room[menu==storage.missionSetup].back,itemAction)=back;
            storage.joinKeys=~0u;
        }
    }
    if (menu == storage.modes || menu == storage.survival ||
            menu == storage.missions || menu == storage.survivalSetup || menu == storage.missionSetup) {
        if (menu == storage.modes) ++storage.modeOpens;
        storage.splitSessionActive = 1;
        storage.pendingMapInput = menu == storage.survivalSetup || menu == storage.missionSetup;
    }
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
        field<U32>(part,0x48)&=~3u; // Never inherit focus/hover from Solo.
        if (i == 0) {
            field<const char*>(part, 0) = newButtonName;
            field<const HandlerSet*>(part, itemAction) = appendScript(storage, actionScript);
        }
        if ((i == 0 && !field<const HandlerSet*>(part, itemAction)) ||
                (i == 3 && (!setLabel(storage, part, tr("SPLIT SCREEN")) || !menu_pulse::splitTitle(storage,part)))) {
            storage.status = 0x200 + i;
            return;
        }
        storage.items[insertAt + i] = part;
    }

    storage.status = 0x300;
    if (!preparePanels(storage, static_cast<Byte*>(context), menu)) return;
    shiftMenuCursor(menu,insertAt,itemsPerRow);
    field<const Byte* const*>(menu, menuItems) = storage.items;
    field<U32>(menu, menuItemCount) = originalCount + itemsPerRow;
    storage.activeMenu = menu;
    storage.status = 4;
}

extern "C" void poll_specops_join() {
    auto& storage = *reinterpret_cast<MenuStorage*>(MENU_DATA_ADDRESS);
#ifdef GUEST_INPUT_ADDRESS
    checkpointGuestProfile();
    if (armory::state().active && !armory::valid()) {
        armory::retire();
        storage.guestModal=0;
    }
    pollGuestMenus(storage);
#endif
    const auto* context = reinterpret_cast<const Byte*>(contextAddress);
    const U32 count = field<U32>(context, menuStackCount);

    bool joining = false, inRoom = false;
    const auto* topPanel=count && count<=16 ? field<const Byte*>(context,menuStack+(count-1)*4) : nullptr;
    const bool baseMap=topPanel && (topPanel==storage.survival || topPanel==storage.missions);
    const bool operation=topPanel && (topPanel==storage.survivalSetup || topPanel==storage.missionSetup);
    if (count > 0 && count <= 16) {
        for (U32 i = 0; i < count; ++i) {
            const auto* active = field<const Byte*>(context, menuStack + i * sizeof(Byte*));
            if (active == storage.join && active==topPanel) joining = true;
            if (active == storage.modes || active == storage.survival ||
                    active == storage.missions || active == storage.survivalSetup || active == storage.missionSetup) {
                inRoom = true;
            }
        }
    }

#ifdef GUEST_INPUT_ADDRESS
    const bool privateShop=armory::state().active!=0;
    if (storage.guestModal && (!twoLocalClients() ||
        (privateShop ? !armory::focused() : (!count ||
         !reinterpret_cast<void*(*)(U32)>(0x547980)(contextAddress))))) {
        if (twoLocalClients()) {
            if (!storage.guestReplied) rejectMenu(1,storage.guestModal-1);
            if (!privateShop) reinterpret_cast<void(*)(U32,U32)>(0x53ADA0)(0,~0x10u);
        }
        armory::retire();
        storage.guestModal=0;
    }
    syncArmory(context,count);
    local_pause::sync(context,count);
    pad_controls::refresh(topPanel);
    if (!storage.splitSessionActive && campaign_menu::route()!=campaign_menu::mission) storage.pendingMapInput = 0;
    if (storage.pendingMapInput && count == 0 && storage.joinedPad &&
            *reinterpret_cast<const U32*>(P1_KEYCATCHERS_ADDRESS + 8) == 6 &&
            *reinterpret_cast<const U32*>(P1_KEYCATCHERS_ADDRESS + 0x188 + 8) == 6 &&
            *reinterpret_cast<const U32*>(0x1E02B0C) == 4) {
        // The loading transition can empty the menu stack but leave KEYCATCH_UI
        // set. Use the same masked release as the native closeingame handler.
        storage.pendingMapInput = 0;
        using RemoveKeyCatcher = void (__cdecl *)(U32, U32);
        reinterpret_cast<RemoveKeyCatcher>(0x53ADA0)(0, ~0x10u);
    }
    // Run unified native Xbox & PlayStation P1 controller polling across EVERY UI menu from boot!
    U32 unifiedMask = 0u;
    const bool anyUiOpen = local_menu::owner() || (count > 0 && count <= 16) ||
                           ((*reinterpret_cast<const U32*>(P1_KEYCATCHERS_ADDRESS) & 0x10u) != 0u);
    if (anyUiOpen) {
        using UnifiedInputFn = U32 (__cdecl *)(void*, void*, void*, void*, U32, U32, U32, void*);
        U32 navFlags = 0xA0000000u | 2u; // menu-wide controller mode + uiOpen
        if (joining && !inRoom) navFlags |= 1u;
        if ((joining || storage.joinedPad) && storage.status==4 && local_menu::desktop().host)
            navFlags|=1024u;
        if (baseMap || operation) navFlags|=128u;
        if (inRoom && !joining && !twoLocalClients()) navFlags|=256u;
        if (topPanel && (textEquals(field<const char*>(topPanel,4),"main_specops") ||
                         textEquals(field<const char*>(topPanel,4),"main_campaign"))) navFlags|=512u;
        if (topPanel && stock_prompt::maps(field<const char*>(topPanel,4))) navFlags|=2048u|512u;
        if (local_pause::state().seat==2) navFlags|=16u;
        if (storage.splitSessionActive || storage.guestModal || (campaign_menu::route() && storage.joinedPad)) navFlags |= 8u;
        if (storage.guestModal && (!privateShop || (local_menu::owner()&2))) navFlags |= 16u;
        if (topPanel && (topPanel==storage.guestSelect || topPanel==storage.guestDevicePanel ||
                         topPanel==identity::panel().editor) &&
                storage.joinedPad!=keyboardSeat)
            navFlags |= 16u;
        armory::Binding guestKeys((local_menu::owner()&2)!=0 && !local_menu::guestPC());
        if (local_menu::owner()&2) navFlags |= 64u;
        if (twoLocalClients()) navFlags |= 8u | 32u;
        unifiedMask = reinterpret_cast<UnifiedInputFn>(GUEST_INPUT_ADDRESS)(
            nullptr, nullptr, nullptr,
            reinterpret_cast<void*>(GUEST_INPUT_STATE_ADDRESS),
            storage.joinedPad, 16u, navFlags, nullptr);
    }
#endif

    if (storage.status != 4) return;

    if (topPanel && topPanel==identity::panel().editor) identity::edit(storage,false);
    menu_pulse::update(storage,topPanel);
    if (!count || count > 16) return;
    if (!storage.xinputChecked) {
        loadInputApis(storage);
        storage.xinputChecked = 1;
    }
#ifdef GUEST_INPUT_ADDRESS
    prompts::update(storage,context,unifiedMask&255u,
        *reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS+SPLIT_MENU_GESTURE),
        joining,menuHasFocus(storage),inRoom && !joining);
    if (storage.front) stock_prompt::update(storage,topPanel);
#endif
    if (storage.front) {
        auto& ui=*storage.front;
        if (topPanel==storage.modes) operation_room::refresh(ui.mode);
        if (baseMap) operation_room::mapFocus(ui.maps[topPanel==storage.missions],const_cast<Byte*>(topPanel));
        if (operation)
            operation_room::refresh(ui.room[topPanel==storage.missionSetup],(storage.joinKeys&128u)!=0 && storage.joinKeys!=~0u);
        for (U32 i=0;i<2;++i) {
            if (topPanel==ui.packs[i]) operation_room::refresh(ui.pack[i]);
            if (topPanel==ui.dlc[i]) inRoom=true;
        }
        if (topPanel==ui.chaos) inRoom=true;
    }
    if (!joining && !inRoom) {
        storage.joinKeys=~0u;
        storage.pressedMask=storage.backPressedMask=~0u;
        storage.keyStateMask=3u;
        return;
    }

    using GetTicks = U32 (__attribute__((stdcall)) *)();
    const U32 now = api<GetTicks>(0x7E224C)();
    if (now == storage.lastPoll) return;
    storage.lastPoll = now;
    ++storage.padPolls;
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
    U32 shortcuts=unifiedMask>>24;
    if (focused && storage.getKeyState) {
        if (storage.getKeyState('X')<0) shortcuts|=4;
        if (storage.getKeyState('Y')<0) shortcuts|=8;
        if (storage.getKeyState(0x70)<0 || storage.getKeyState('G')<0) shortcuts|=64;
        if (storage.getKeyState('Y')<0 && inRoom) shortcuts|=128;
        if (storage.getKeyState(0x71)<0) shortcuts|=16; // F2
        if (storage.getKeyState(0x72)<0) shortcuts|=32; // F3
    }
    const U32 actions=shortcuts & ~storage.joinKeys;
    storage.joinKeys=focused ? shortcuts : ~0u;

    if (focused && (actions&64u) && (operation || baseMap)) {
        auto* summary=baseMap ? storage.front->maps[topPanel==storage.missions].summary :
                              storage.front->room[topPanel==storage.missionSetup].summary;
        using Action=void (*)(const Byte*,Byte*,const HandlerSet*);
        reinterpret_cast<Action>(0x61D050)(context,summary,field<const HandlerSet*>(summary,itemAction));
        return;
    }

    const U32 oldPad = storage.joinedPad;
    const U32 newPresses = pressed & ~storage.pressedMask;
    if (oldPad == keyboardSeat) {
        storage.joinedPad = keyboardSeat;
        if (joining && !inRoom && backKeyPressed) storage.joinedPad = 0;
    } else {
        storage.joinedPad = admitUnifiedPad(oldPad, storage.sampledMask, storage.pressedMask,
                                            connected, pressed, focused && joining && !inRoom);
        const U32 ob = slotToBit(oldPad);
        if (focused && joining && !inRoom && oldPad && ob < 8u && ((backPressed & ~storage.backPressedMask) & (1u << ob))) {
            storage.joinedPad = 0;
        }
        if (joining && !inRoom && storage.joinedPad == 0 && tabPressed) {
            storage.joinedPad = keyboardSeat;
        }
    }
    if (joining && storage.pendingJoin) {
        if (storage.pendingJoin==1 && !oldPad) storage.joinedPad=keyboardSeat;
        if (storage.pendingJoin==2) storage.joinedPad=0;
        storage.pendingJoin=0;
    }
    if (oldPad!=storage.joinedPad) {
#ifdef GUEST_INPUT_ADDRESS
        auto& pc=local_menu::desktop();
        pc.valid=pc.cycle=0;
        // J2 leaving, unplugging or changing profiles cannot vacate J1.
        if (storage.joinedPad==keyboardSeat && storage.prompts && storage.prompts->host)
            pc.host=*reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS+56);
#endif
        storage.guestId=0;
        if (storage.joinedPad) {
            identity::join(storage);
            refreshGuestCard(storage);
        } else local_menu::personal().alias[0]=0;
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
    if (focused && joining && !inRoom) {
        const HandlerSet* next=nullptr;
        if (actions&2) next=field<const HandlerSet*>(storage.joinGuest.waitingItems[12],itemAction);
        else if (actions&4) next=storage.hostProfile;
        else if (actions&8) next=storage.hostDevice;
        else if ((actions&16) && storage.joinedPad) next=storage.guestProfile;
        else if ((actions&32) && storage.joinedPad && storage.guestId) next=storage.guestDevice;
        else if (oldPad && oldPad==storage.joinedPad && (padContinue || keyboardContinue || (actions&1)))
            next=storage.chooseMode;
        // Confirm the highlighted action for the requesting player, keeping
        // the independent X/Y shortcuts and the other player's seat intact.
        if ((actions&1 || padContinue || keyboardContinue) && !(actions&62u) &&
                oldPad==storage.joinedPad) {
            auto** list=field<Byte**>(storage.join,menuItems);
            for (U32 i=0;i<field<U32>(storage.join,menuItemCount);i++) {
                auto* b=list[i];
                if (!(field<U32>(b,0x48)&2u) || field<U32>(b,itemType)!=1) continue;
                const auto* id=field<const char*>(b,0);
                const bool guest=id && startsWith(id,"join_guest");
                if (guest ? (padContinue || keyboardContinue) : bool(actions&1))
                    next=field<const HandlerSet*>(b,itemAction);
                break;
            }
        }
        if (!next) return;
        using RunAction = void (*)(const Byte*, Byte*, const HandlerSet*);
        reinterpret_cast<RunAction>(0x61D050)(context, storage.joinContinue, next);
    }
}
