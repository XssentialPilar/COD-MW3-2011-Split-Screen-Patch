#pragma once

// Local Spec Ops only. The PC controller lookup at 4A1270 always returns
// zero. Keep the server's second 0x2000-byte bank separate from the native
// host files, including when the two players use the same input device.
namespace guest_profile {
constexpr U32 size=0x1FFC;
struct Bank { U32 prefix; Byte data[size]; };
struct Record {
    U32 magic, high, low, profile;
    Bank bank;
    U32 digest;
};
// Native integer local variable (4566D0, 40B270). The singleton table
// returned by 532AD0 otherwise replays the host's latest animation in J2.
struct Clock { U32 type; const char* name; U32 start; };
enum Channel { credits, challenge, performance, unlock, armory, channels };
struct State {
    Record record;
    char path[128];
    U32 writable, dirty, stamp, changed;
    Clock timers[channels];
    U32 balance, initialized, retry;
    U32 detached,paused;
    Bank temporary;
    U32 pendingDisplay,queuedAt;
};
static_assert(sizeof(Bank)==0x2000 && sizeof(State)<=0x4200);
inline State& state() { return *reinterpret_cast<State*>(MENU_DATA_ADDRESS+SPLIT_MENU_OFFSET+0x100); }
inline const Byte* server() {
    // 517C00 returns sv_client[n]+1A34. 5D9125 checks the receive mask.
    if (*reinterpret_cast<const Byte*>(0x1E02AC5+0x3E78)!=0x7F) return nullptr;
    return reinterpret_cast<const Byte*>(0x1E006C8+0x3E78);
}
inline U32 digest(const Record& r) {
    return split_profiles::hash(reinterpret_cast<const Byte*>(&r),sizeof(Record)-4);
}
inline bool save(State& s) {
    if (!s.dirty) return true;
    s.record.digest=digest(s.record);
    if (!s.writable || !split_profiles::writeAtomic(s.path,&s.record,sizeof(Record))) return false;
    s.dirty=0;
    return true;
}
inline bool sameSchema(const Byte* a,const Byte* b) {
    // 5014A0 writes only the definition version and checksum.
    for (U32 i=0;i<8;++i) if (a[i]!=b[i]) return false;
    return true;
}
inline U32 uiTime() { return *reinterpret_cast<const U32*>(0x1BF9574); } // 54D219
inline void makePath(char* path,U32 high,U32 low,U32 profile) {
    char* end=appendText(path,"players2\\mw3ss_profiles\\guest_");
    end=appendHex64(end,high,low);
    *end++='_';
    appendText(appendUint(end,profile),".j2");
}
inline bool matches(const Record& r,U32 high,U32 low,U32 id) {
    return r.magic==0x3147324A && r.high==high && r.low==low && r.profile==id &&
           digest(r)==r.digest;
}
// Called only on admission/profile transitions. Read a preview without
// replacing the current server bank or writing any profile files.
U32 previewXp(U32 id,Byte* scratch) {
    U32 hi,lo;
    getCurrentXuid(hi,lo);
    if ((!hi && !lo) || !id) return 0;
    char path[128];
    makePath(path,hi,lo,id);
    auto& saved=state();
    static_assert(sizeof(Record)<=0x2100);
    if (!scratch) return 0;
    auto& disk=*reinterpret_cast<Record*>(scratch);
    const Record* rec=&saved.record;
    if (!saved.dirty || rec->high!=hi || rec->low!=lo || rec->profile!=id) {
        if (split_profiles::exact(path,&disk,sizeof(disk))!=FileResult::ok ||
            !matches(disk,hi,lo,id)) return 0;
        rec=&disk;
    }
    U32 xp;
    __builtin_memcpy(&xp,rec->bank.data+8,4);
    return xp;
}
inline void trigger(Channel which) {
    auto& timer=state().timers[which];
    timer.start=uiTime();
    state().initialized |= 1u<<which;
}
// surhud_display is a script notification, not an interactive popup.
// A reliable command can precede the final credit delta in the same batch.
// Drive the balance clock from the committed amount instead.
void presentDisplay(const Byte* data) {
    const auto* name=reinterpret_cast<const char*>(data+2288);
    if (textEquals(name,"challenge")) trigger(challenge);
    else if (textEquals(name,"performance")) trigger(performance);
    else if (textEquals(name,"unlock")) trigger(unlock);
    else if (textEquals(name,"armory")) trigger(armory);
}
void displayEvent() {
    auto& s=state();
    const auto* data=server();
    s.pendingDisplay=!data;
    if (data) presentDisplay(data);
    else s.queuedAt=uiTime();
}
}

extern "C" const guest_profile::Bank* split_seed_player_data(U32 controller,U32 seat) {
    using namespace guest_profile;
    const auto* native=reinterpret_cast<const Bank*(*)(U32)>(0x52D7B0)(controller);
    if (seat!=1 || *reinterpret_cast<const Byte*>(0xA98AAC) ||
        *reinterpret_cast<const U32*>(0x9310F0)!=2) return native;
    State& s=state();
    s.pendingDisplay=0;
    if (*reinterpret_cast<const U32*>(CAMPAIGN_PLAYING)) {
        save(s);
        s.initialized=s.changed=0;
        s.detached=1;
        s.temporary={};
        copyBytes(s.temporary.data,native->data,8);
        return &s.temporary;
    }
    U32 high,low;
    getCurrentXuid(high,low);
    const auto& menus=*reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS);
    U32 profile=menus.profDb.activeId;
    bool valid=!menus.profileIoFailed;
    if (!menus.profLoaded) {
        ProfileDatabase db{};
        const auto status=readDatabase(database,db);
        valid=status!=FileResult::failed;
        profile=status==FileResult::ok ? db.activeId : 1u;
    }
    // Registration can explicitly select another guest bank. Only an
    // existing ID is valid. Its host .stat files always stay untouched.
    if (menus.splitSessionActive && menus.joinedPad) {
        // The registration screen differentiates a temporary guest from
        // an explicitly selected profile, including the first profile.
        profile=0;
        for (U32 i=0;i<menus.profDb.count;++i)
            if (menus.profLoaded && menus.guestId && menus.profDb.entries[i].id==menus.guestId)
                profile=menus.guestId;
    }
    const bool flushed=save(s);
    auto& r=s.record;
    if (!flushed && r.high==high && r.low==low && r.profile==profile &&
        sameSchema(r.bank.data,native->data)) {
        s.detached=0;
        s.changed=0;
        s.initialized=0;
        return &r.bank;
    }
    if (!flushed) {
        // Keep the unsaved record and its original path intact. A new
        // player's session must never be checkpointed over that record.
        s.initialized=0;
        s.changed=0;
        s.detached=1;
        s.temporary={};
        copyBytes(s.temporary.data,native->data,8);
        return &s.temporary;
    }
    s={};
    if (valid && profile && (high || low)) {
        ensureProfileDirs();
        makePath(s.path,high,low,profile);
        const auto status=split_profiles::exact(s.path,&r,sizeof(r));
        if (status==FileResult::ok && matches(r,high,low,profile) &&
            sameSchema(r.bank.data,native->data)) {
            s.writable=1;
            return &r.bank;
        }
        // A locked, incompatible or damaged record must never be replaced.
        s.writable=status==FileResult::absent;
    }
    r={};
    r.magic=0x3147324A;
    r.high=high;
    r.low=low;
    r.profile=profile;
    copyBytes(r.bank.data,native->data,8);
    return &r.bank;
}

extern "C" U32 split_guest_expression() {
    // Expressions execute against physical UI slot 0 even for the second HUD.
    // A modal evaluated outside either draw belongs to the armory requester.
    const auto scope=*reinterpret_cast<const U32*>(GUEST_INPUT_STATE_ADDRESS-560+176);
    const auto& shop=armory::state();
    const auto& pause=local_pause::state();
    if (pause.seat && !shop.bound && (pause.painting || (scope!=1 && scope!=2)))
        return pause.seat==2 && twoLocalClients();
    return (shop.bound || scope==2 || (scope!=1 && !shop.active &&
        (local_menu::owner()==2 || reinterpret_cast<const MenuStorage*>(MENU_DATA_ADDRESS)->guestModal)))
        && twoLocalClients();
}

extern "C" const Byte* split_read_player_data(U32 controller) {
    if (split_guest_expression()) {
        const auto* data=guest_profile::server();
        const auto& s=guest_profile::state();
        return data ? data : (s.detached ? s.temporary.data : s.record.bank.data);
    }
    return reinterpret_cast<const Byte*(*)(U32)>(0x4B75E0)(controller);
}

extern "C" const guest_profile::Clock* split_integer_local(U32 table,const char* key) {
    using namespace guest_profile;
    const auto native=reinterpret_cast<const Clock*(*)(U32,const char*)>(0x4566D0);
    if (!startsWith(key,"surHUD_") || !split_guest_expression()) return native(table,key);
    Channel index;
    if (textEquals(key,"surHUD_credits_animate")) index=credits;
    else if (textEquals(key,"surHUD_ch_animate")) index=challenge;
    else if (textEquals(key,"surHUD_performance_animate")) index=performance;
    else if (textEquals(key,"surHUD_unlock_animate")) index=unlock;
    else if (textEquals(key,"surHUD_armory_unlock_animate")) index=guest_profile::armory;
    else return native(table,key);
    auto& s=state();
    if (index==credits) {
        const auto* data=server();
        if (data) {
            U32 next;
            __builtin_memcpy(&next,data+2713,sizeof(next));
            if (next!=s.balance) {
                s.balance=next;
                trigger(credits);
            }
        }
    }
    auto& timer=s.timers[index];
    timer.name=key;
    if (!(s.initialized & (1u<<index))) timer.start=uiTime()-60000u;
    return &timer;
}

void captureGuestProfile() {
    if (*reinterpret_cast<const U32*>(CAMPAIGN_PLAYING)) return;
    __atomic_store_n(&guest_profile::state().changed,1u,__ATOMIC_RELEASE);
}

void checkpointGuestProfile() {
    using namespace guest_profile;
    auto& s=state();
    // A temporary guest also owns its HUD. The notification sometimes
    // arrives before the last stat fragment of the same batch.
    if (s.pendingDisplay) {
        if (!twoLocalClients() || *reinterpret_cast<const U32*>(CAMPAIGN_PLAYING) ||
            uiTime()-s.queuedAt>1000u) s.pendingDisplay=0;
        else if (const auto* data=server()) {
            s.pendingDisplay=0;
            presentDisplay(data);
        }
    }
    if (!s.writable) return;
    const U32 now=*reinterpret_cast<const U32*>(0x984B78);
    const bool playing=twoLocalClients();
    if (!s.detached && playing && !*reinterpret_cast<const U32*>(CAMPAIGN_PLAYING) &&
        __atomic_exchange_n(&s.changed,0u,__ATOMIC_ACQUIRE)) {
        const auto* data=server();
        if (data && sameSchema(s.record.bank.data,data)) {
            copyBytes(s.record.bank.data,data,size);
            s.dirty=1;
        } else if (!data) {
            // The stat fragments may arrive after the notification.
            __atomic_store_n(&s.changed,1u,__ATOMIC_RELEASE);
        }
    }
    // Coalesce rapid challenge and animation deltas. Publish only from the
    // UI thread and keep the path fixed until the next server admission.
    const bool paused=playing && local_pause::state().seat;
    const bool enteringPause=paused && !s.paused;
    s.paused=paused;
    const U32 clock=now ? now : 1u;
    if (s.dirty && (!s.stamp || clock-s.stamp>=5000u || enteringPause || (!playing && !s.retry))) {
        s.stamp=clock;
        s.retry=!save(s);
    }
}
