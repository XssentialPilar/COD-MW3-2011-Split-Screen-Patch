// IW5SP 1.9 SP, x86. The host cg is constructed by the game. The guest cg
// lives at a stable address for the entire map, including both snapshot buffers
// and the mutable XAnim definitions referenced by its two first-person trees.
using Word = unsigned;
using Byte = unsigned char;
static_assert(sizeof(void*) == 4);

#include "split_local_motion.hpp"
#include "split_local_menu.h"

namespace {
using namespace split_motion;
constexpr Word hostBase = 0x96F098;
constexpr Word cgBytes = 0x388AC;
constexpr Word psBytes = 0xAD54;
constexpr Word predicted = 0x984B88;
constexpr Word refdef = 0x98F948;
constexpr Word firstSnapshot = 0x96F0C4;

struct Cg {
    Word header[9];
    Word* previous;
    Word* current;
    Word snapshots[2][psBytes / 4];
    Word rest[(cgBytes - 0x2C - 2 * psBytes) / 4];
    Word& at(Word nativeAddress) {
        return *reinterpret_cast<Word*>(reinterpret_cast<Byte*>(this) + (nativeAddress - hostBase));
    }
};
struct Hand {
    void* object;
    void* tree;
    void* model;
    int animation;
    Word state;
};
struct Blur {
    Word priority, timeBase, start, end;
    float from, target, current;
};
struct Shake { Word words[0x94 / 4]; };
// The first-person draw follows the camera, with unrelated native work in
// between. Carry the visual sample across that gap, never a live PS pointer.
struct FirstPersonFrame {
    MotionSample pose;
    Word stamp, elapsed, commandTime, valid;
};
static_assert(sizeof(FirstPersonFrame) == 72);
struct Storage {
    Cg guest;
    Hand hands[2];
    volatile Word ownerThread;
    Word ready;
    Word sceneRef;
    Word presentation;
    Word initialized;
    struct { Word time; const void* object; } animationClock[2][2];
    SeatMotion motion[2];
    SeatMotion bodyMotion[2];
    Blur blur[2];
    Shake shake[2];
    Word mixOwner; // 0 idle, 1 host, 2 guest
    ViewClock clock[2];
    FirstPersonFrame firstPerson[2];
    AimTrack aim[2];
    Word drawAim[2];
    Word guestStance;
};
static_assert(sizeof(Cg) == cgBytes && sizeof(Hand) == 0x14);
static_assert(__builtin_offsetof(Storage, ownerThread) == 0x388D4);
static_assert(__builtin_offsetof(Storage, presentation) == 0x388E0);
static_assert(__builtin_offsetof(Storage, motion) == 0x38908);
static_assert(sizeof(Blur) == 0x1C && sizeof(Shake) == 0x94);
static_assert(__builtin_offsetof(Storage, blur) == 0x38C98);
static_assert(__builtin_offsetof(Storage, shake) == 0x38CD0);
static_assert(__builtin_offsetof(Storage, clock) == 0x38DFC);
static_assert(__builtin_offsetof(Storage, firstPerson) == 0x38E1C);
static_assert(sizeof(AimTrack)==24 && sizeof(Storage) == 0x38EE8);
static_assert(firstSnapshot + 2 * psBytes == 0x984B6C);
static_assert(predicted + psBytes == 0x98F8DC);

Storage& storage() { return *reinterpret_cast<Storage*>(PLAYER_CONTEXT_DATA); }
Cg& host() { return *reinterpret_cast<Cg*>(hostBase); }
Word threadId() {
    Word id;
    asm volatile("movl %%fs:0x24, %0" : "=r"(id));
    return id;
}
void copyWords(Word* dst, const Word* src, Word bytes) {
    Word count = bytes / 4;
    asm volatile("cld; rep movsl" : "+D"(dst), "+S"(src), "+c"(count) :: "memory", "cc");
}
void clearWords(void* dst, Word bytes) {
    Word count = bytes / 4;
    asm volatile("cld; rep stosl" : "+D"(dst), "+c"(count) : "a"(0) : "memory", "cc");
}

// Release in native order: unbind the DObj from its permanent client handle,
// then free the XAnimTree. Its XAnim descriptors remain valid through both calls.
void releaseGuestHands() {
    Storage& s = storage();
    const bool poolLive = *reinterpret_cast<const Word*>(0x17BCEC4) != 0;
    for (Word i = 0; i < 2; ++i) {
        if (poolLive)
            reinterpret_cast<void (*)(Word, Word)>(0x47E630)(0x802 + i, 0);
        if (s.hands[i].tree)
            reinterpret_cast<void (*)(void*)>(0x46B180)(s.hands[i].tree);
    }
    clearWords(s.hands, sizeof(s.hands));
    clearWords(s.animationClock[1], sizeof(s.animationClock[1]));
}

void releaseGuest() {
    Storage& s = storage();
    s.ownerThread = 0;
    s.sceneRef = 0;
    s.presentation = 0;
    releaseGuestHands();
    clearWords(s.motion, sizeof(s.motion));
    clearWords(s.bodyMotion, sizeof(s.bodyMotion));
    clearWords(s.clock, sizeof(s.clock));
    clearWords(s.firstPerson, sizeof(s.firstPerson));
    clearWords(s.aim, sizeof(s.aim));
    clearWords(&s.blur[1], sizeof(Blur));
    clearWords(&s.shake[1], sizeof(Shake));
    s.mixOwner = 0;
    s.guestStance=0;
    s.ready = 0;
    s.initialized = 0;
    clearWords(&s.guest, sizeof(s.guest));
}

void initializeGuest() {
    if (storage().initialized) return;
    Cg& g = storage().guest;
    g.at(hostBase) = 1;
    g.at(0x96F09C) = 1;
    g.at(0x98F8DC) = 0x9AC1A4; // centity for entity 1, owned by the world.
    g.at(0x9A7904) = static_cast<Word>(-1);
    // Native CG/UI initialization at 0x48573C and 0x4F3DA2.
    g.at(0x9A0A38) = g.at(0x9A0A98) = 0x00100000;
    g.at(0x994598) = 1;
    // Match 4FD5B0 when the guest joins after the native map init loop
    // or is rebuilt after a clock rollback. Later script toggles win.
    g.at(0x9945A4) = 1;  // HUD enabled
    g.at(0x994518) = 1;  // first view smoothing sample
    g.at(0x98F940) = ~0u;
    g.at(0x98F944) = *reinterpret_cast<const Word*>(0x837418);
    g.at(0x9A09DC) = reinterpret_cast<Word (*)(Word)>(0x4AAEB0)(0);
    g.at(0x994470) = 0x3F800000;
    g.at(0x98F9BC) = *reinterpret_cast<const Word*>(0x86A19C);
    g.at(0x98F9C0) = g.at(0x98F9BC);
    g.at(0x98F9C4) = *reinterpret_cast<const Word*>(0x855B0C);
    g.at(0x98F9C8) = g.at(0x99446C) = g.at(0x98F9C4);
    storage().initialized = 1;
}

// The two playerState pointers refer to buffers INSIDE the owning cg. Repeated
// times can carry damage or inventory changes. Refresh without rotating history.
Word publish(const Word* source) {
    Storage& s = storage();
    if (!source || source[0x104 / 4] != 1) return 0;
    Cg& g = s.guest;
    Word*& previous = g.previous;
    Word*& current = g.current;
    if (s.motion[1].count && static_cast<int>(source[0] - s.motion[1].samples[s.motion[1].count - 1].time) < 0)
        releaseGuest();
    Word* first = g.snapshots[0];
    Word* second = g.snapshots[1];
    initializeGuest();
    if (!s.ready && !g.at(0x984B78))
        copyWords(&g.at(0x984B70),&host().at(0x984B70),0x10);
    // A native snapshot callback may already have installed its own previous
    // and current buffers. Don't rotate or overwrite a network snapshot here.
    const bool privateBuffer = current == first || current == second;
    const bool nativeSnapshot = privateBuffer && current[0x104 / 4] == 1 && g.at(0x984B6C);
    if (!privateBuffer || (!nativeSnapshot && !s.ready)) {
        current = first;
        previous = second;
        copyWords(previous, source, psBytes);
    } else if (!nativeSnapshot && current[0] != source[0]) {
        previous = current;
        current = current == first ? second : first;
    }
    if (!nativeSnapshot) copyWords(current, source, psBytes);
    // The PC selector is normally changed by keyboard commands on client
    // zero. The guest switches through its own command queue. Keep the
    // inventory HUD on the server-confirmed item, including on replay.
    const Word item=source[0x330/4];
    if (g.at(0x9945BC)!=item && !(source[0x334/4]&2u)) {
        g.at(0x9945BC)=item;
        g.at(0x9945C0)=0;
        g.at(0x9950C8)=0; // renew native inventory fade in enterGuest()
    }
    copyWords(&g.at(predicted), source, psBytes);
    recordMotion(s.motion[1], playerPose(source));
    s.aim[1].record(source,s.motion[1].count>1);
    if (!s.ready) {
        // Seed event cursors at join, before any guest presentation callbacks.
        const Word saved = s.ownerThread;
        s.ownerThread = threadId();
        reinterpret_cast<void (*)()>(0x426910)();
        s.ownerThread = saved;
    }
    s.ready = 1;
    return reinterpret_cast<Word>(&g.at(predicted));
}

bool cameraPlaying(Word seat) {
    const bool ui = (*reinterpret_cast<const Word*>(LOCAL_CONNECTION_BASE) & 0x10) ||
                    *reinterpret_cast<const int*>(0x1C00ED4)>0;
    return storage().motion[seat].count>1 && !local_menu::blocksInput(seat,ui);
}

// 4C3010 prepares both bodies before 42C49B selects the actual viewer.
// Preview that viewer's phase without advancing either clock. Only the
// later camera callback commits a timestamp. This keeps the other player's
// body on the same interpolation timeline as the world seen by this viewer.
float previewPhase(Word viewer, Word now) {
    ViewClock preview = storage().clock[viewer];
    preview.advance(now,host().at(0x984B74),cameraPlaying(viewer));
    return preview.phase;
}

// The authoritative playerState already contains the result of this seat's input.
// Publish native entity/targeting state without executing movement or weapon events twice.
Word publishLocalSeat(const Word* authority) {
    if (!authority) return 0;
    const Word seat = authority[0x104 / 4];
    if (seat > 1) return 0;
    Storage& s = storage();
    if (seat == 1) {
        if (!publish(authority)) return 0;
    } else {
        copyWords(&host().at(predicted), authority, psBytes);
        recordMotion(s.motion[0], playerPose(authority));
        s.aim[0].record(authority,s.motion[0].count>1);
    }
    const Word saved = s.ownerThread;
    s.ownerThread = seat ? threadId() : 0;
    reinterpret_cast<void (*)(Word)>(LOCAL_ENTITY_PROJECT)(seat);
    // 430050 has just evaluated the native world body, including its upright
    // angles. Store this result before changing the client-side display pose.
    // 569E30 reads these same fields for the model, lighting and attachments.
    auto* pose = reinterpret_cast<Byte*>(0x9AC010 + 0x194 * seat);
    MotionSample body = playerPose(authority);
    __builtin_memcpy(body.origin, pose + 0x10, sizeof(body.origin));
    __builtin_memcpy(body.angles, pose + 0x1C, sizeof(body.angles));
    recordMotion(s.bodyMotion[seat], body);
    const Word now = host().at(0x984B78);
    const MotionSample display = cameraMotion(s.bodyMotion[seat], now, previewPhase(1-seat,now));
    __builtin_memcpy(pose + 0x10, display.origin, sizeof(display.origin));
    __builtin_memcpy(pose + 0x1C, display.angles, sizeof(display.angles));
    s.ownerThread = saved;
    return 1;
}

// World DObjs can be skinned on workers using the native render-space origin.
// 4B0895 publishes this translation for the renderer at 2516A9C. Both CGs
// must express bones in that basis; the camera eye at refdef+18 stays private.
void bindGuestSkeletonOrigin(Cg& guest) {
    __builtin_memcpy(&guest.at(refdef + 0x4C), &host().at(refdef + 0x4C), 3 * sizeof(float));
}

void prepareViewOrigin(Cg& g, const MotionSample& view) {
    const Word* ps = &g.at(predicted);
    const Word link = ps[0x19C / 4];
    const float* origin = view.origin;
    float eyeHeight = view.eyeHeight;
    if ((ps[0x14 / 4] & 4) && link < 0x7FF) {
        const auto* entity = reinterpret_cast<const Word*>(0x9AC010 + 0x194 * link);
        if (entity[0x17C / 4] & 1) {
            origin = reinterpret_cast<const float*>(entity + 0x10 / 4);
            eyeHeight = 0;
        }
    }
    float point[3];
    __builtin_memcpy(point, origin, sizeof(point));
    point[2] += eyeHeight;
    __builtin_memcpy(&g.at(refdef + 0x18), point, sizeof(point));
    if (&g != &host()) bindGuestSkeletonOrigin(g);
}

void setCameraPose(Word* ps, const MotionSample& pose) {
    ps[0x18 / 4] = pose.bobCycle;
    __builtin_memcpy(ps + 0x1C/4, pose.origin, sizeof(pose.origin));
    __builtin_memcpy(ps + 0x28/4, pose.velocity, sizeof(pose.velocity));
    __builtin_memcpy(ps + 0x11C/4, &pose.eyeHeight, 4);
    __builtin_memcpy(ps + 0x10C/4, pose.angles, sizeof(pose.angles));
}

// Only the two positional world events that enter through 442D00 use
// this bridge. Native attenuation runs again against each camera's eye.
void worldShake(const Word* args) {
    Storage& s=storage();
    const auto shake=reinterpret_cast<void(*)(Word,Word,Word,Word,Word)>(0x424090);
    const Word saved=s.ownerThread;
    const bool split=!*reinterpret_cast<const Byte*>(0xA98AAC) &&
        *reinterpret_cast<const Word*>(0x9310F0)==2;
    if (!split || (saved && saved!=threadId())) {
        shake(args[0],args[1],args[2],args[3],args[4]);
        return;
    }
    s.ownerThread=0;
    shake(0,args[1],args[2],args[3],args[4]);
    // A shared event can precede J2's first camera. Use the world clock
    // for its start, then restore the guest's own presentation time.
    auto& clock=s.guest.at(0x984B78);
    const Word previous=clock;
    clock=host().at(0x984B78);
    s.ownerThread=threadId();
    shake(1,args[1],args[2],args[3],args[4]);
    s.ownerThread=saved;
    clock=previous;
}

void buildLocalCamera(Word seat) {
    Storage& s = storage();
    Cg& cg = seat ? s.guest : host();
    const auto build = reinterpret_cast<void (*)(Word)>(0x575830);
    // The PC tick at 45E134 belongs to the input path. J2 can be idle or
    // downed without receiving that tick. Interpolate by absolute time before
    // the camera samples the radius, including the final transition to zero.
    auto& blur=s.blur[seat];
    // During map entry the script can start a guest fade before the first
    // presentation clock. Zero is also the native tick's inactive sentinel.
    // Anchor that queued duration once, without rearming completed fades.
    if (seat && !blur.start && !blur.timeBase && (blur.end || blur.target!=blur.current)) {
        const Word time=*reinterpret_cast<const Word*>(0xA86184);
        if (time) {
            blur.start=time;
            blur.end+=time;
        }
    }
    if (blur.start)
        reinterpret_cast<void (*)(Word)>(0x463FB0)(seat);
    const SeatMotion& motion = s.motion[seat];
    auto& frame = s.firstPerson[seat];
    frame.valid = 0;
    if (!motion.count) { build(seat); return; }
    const Word now = cg.at(0x984B78);
    Word* ps = &cg.at(predicted);
    const MotionSample saved = playerPose(ps);
    const bool playing=cameraPlaying(seat);
    ViewClock& clock=s.clock[seat];
    const Word step=cg.at(0x984B74), previous=cg.at(0x984B7C);
    const Word elapsed=clock.advance(now,step,playing);
    MotionSample view = cameraMotion(motion, now, clock.phase);
    if (playing) {
        const auto* client = reinterpret_cast<const Word*>(LOCAL_CLIENT_BASE + seat * LOCAL_CLIENT_STRIDE);
        applyLocalLook(view, saved, client, now);
    }
    const Word rawAim = ps[0x338/4];
    s.drawAim[seat] = s.aim[seat].visual(ps,now);
    ps[0x338/4] = s.drawAim[seat];
    setCameraPose(ps, view);
    prepareViewOrigin(cg, view);
    // 4E62D0 updates the game clock per pass. Consumers within 575830
    // (57490B, 574EEF, 575377) need this view's previous sample instead.
    cg.at(0x984B74)=elapsed;
    cg.at(0x984B7C)=now-elapsed;
    build(seat);
    ps[0x338/4] = rawAim;
    cg.at(0x984B74)=step;
    cg.at(0x984B7C)=previous;
    setCameraPose(ps, saved);
    copyWords(reinterpret_cast<Word*>(&frame.pose),reinterpret_cast<const Word*>(&view),sizeof(view));
    frame.stamp = now;
    frame.elapsed = elapsed;
    frame.commandTime = saved.time;
    frame.valid = 1;
}

// 4C7380 builds the viewmodel after 575830 has returned. 5786BA reads
// cg.frametime, 64D796 reads PS.bobCycle, and 47E8EE reads the eye origin.
// Use precisely the camera's sample. No second interpolation or XAnim tick.
void drawFirstPerson(Word seat, Word client) {
    auto draw = reinterpret_cast<void (*)(Word)>(0x4C7380);
    Storage& s = storage();
    auto& frame = s.firstPerson[seat];
    Cg& cg = seat ? s.guest : host();
    Word* ps = &cg.at(predicted);
    const bool current = frame.valid && frame.stamp == cg.at(0x984B78) &&
                         frame.commandTime == ps[0] && frame.pose.movement == ps[1];
    frame.valid = 0;
    if (!current) { draw(client); return; }
    const MotionSample saved = playerPose(ps);
    const Word step = cg.at(0x984B74), previous = cg.at(0x984B7C);
    const Word rawAim = ps[0x338/4];
    ps[0x338/4] = s.drawAim[seat];
    setCameraPose(ps, frame.pose);
    cg.at(0x984B74) = frame.elapsed;
    cg.at(0x984B7C) = frame.stamp - frame.elapsed;
    draw(client);
    ps[0x338/4] = rawAim;
    cg.at(0x984B74) = step;
    cg.at(0x984B7C) = previous;
    setCameraPose(ps, saved);
}

// Native 570780 controls one device-wide channel priority and reverb slot.
// Keep the current source through overlapping effects, independent of the
// camera being drawn. The native function still owns fades, loops and tails.
bool audible(Cg& cg, Word now) {
    const Word start = cg.at(0x9A09E0);
    const Word elapsed = now - start;
    if (!start || static_cast<int>(elapsed) < 0) return false;
    const auto* params = reinterpret_cast<const Byte*>(cg.at(0x9A09DC));
    if (!params || !params[0x20]) return false;
    const Word mixTail = *reinterpret_cast<const Word*>(params + 0x244) +
                         *reinterpret_cast<const Word*>(params + 0x128);
    const Word loopTail = *reinterpret_cast<const Word*>(params + 0x248) +
                          *reinterpret_cast<const Word*>(params + 0x24C);
    return elapsed <= cg.at(0x9A09E4) + (mixTail > loopTail ? mixTail : loopTail);
}

// The assembly adapter restores ownerThread after the native audio call.
Word bindEffectMix() {
    Storage& s = storage();
    const Word now = *reinterpret_cast<const Word*>(0xA86184);
    const bool first = audible(host(), now);
    const bool second = audible(s.guest, now);
    const Word old = s.mixOwner;
    const Word next = second && (!first || old == 2) ? 2 : (first ? 1 : 0);
    if (old && next && old != next)
        (old == 2 ? s.guest : host()).at(0x9A0A00) = 0; // retired end-sound latch
    s.mixOwner = next;
    // On the last release, clear the latch belonging to the former owner.
    const bool guest = (next ? next : old) == 2;
    if (guest) s.guest.at(0x984B78) = host().at(0x984B78);
    s.ownerThread = guest ? threadId() : 0;
    return next ? reinterpret_cast<Word>(&(guest ? s.guest : host()).at(0x9A09DC)) : 0;
}

Word enterGuest() {
    Storage& s = storage();
    if (!s.ready || s.ownerThread) return 0;
    Cg& g = s.guest;
    // Map snapshot pointers and presentation clocks are inputs from the single
    // running world. Embedded player snapshots, poses and XAnim data are private.
    copyWords(&g.at(0x96F0A0), &host().at(0x96F0A0), 8);
    copyWords(&g.at(0x96F0B4), &host().at(0x96F0B4), 8);
    copyWords(&g.at(0x984B70), &host().at(0x984B70), 0x10);
    // The native view setup writes the viewport before the draw callback.
    copyWords(&g.at(refdef), &host().at(refdef), 0x10);
    g.at(0x98F9A0) = g.at(0x984B78);
    const Word now = g.at(0x984B78);
    prepareViewOrigin(g, cameraMotion(s.motion[1], now, previewPhase(1,now)));
    s.sceneRef = reinterpret_cast<Word>(&g.at(refdef));
    s.presentation = 1;
    s.ownerThread = threadId();
    // PC can leave the guest without an initial inventory event. 4813E6
    // fades the items over the last 700 ms, then 55F065 clears the timer.
    // Renew halfway through the configured lifetime to avoid a periodic
    // fade-out on idle controllers. Native events still supply all values.
    if (now && g.at(0x9945A4) && g.at(predicted+4)<6 &&
        !(g.at(predicted+0x10)&0x4000)) {
        // The PC stance key handler is only driven for the host. Dispatch
        // the actual committed stance (also covers forced transitions).
        const Word stance=(g.at(predicted+0xc)&3)+1;
        const auto show=reinterpret_cast<void (*)(Word,Word)>(0x49E350);
        const bool change=s.guestStance && s.guestStance!=stance;
        if (change || (!s.guestStance && stance!=1)) show(1,3);
        if (change || !s.guestStance) show(1,2);
        s.guestStance=stance;
        const Word last=g.at(0x9950C8);
        const auto* fade=*reinterpret_cast<const float* const*>(0xA86ABC);
        if (!last || (fade && fade[3]>0 && now>last && now-last>=fade[3]*500.f))
            show(1,1);
    } else s.guestStance=0;
    return 1;
}

void leaveGuest() {
    Storage& s = storage();
    if (!s.presentation || s.ownerThread != threadId()) return;
    reinterpret_cast<void (*)()>(0x426910)();
    s.ownerThread = 0;
    s.presentation = 0;
}

// These stock callbacks take an explicit seat but use absolute cg operands
// internally. Bind that seat for their duration, including nested callbacks.
Word nativeCallback(Word op, const Word* args) {
    Storage& s = storage();
    const Word oldThread = s.ownerThread;
    initializeGuest();
    s.ownerThread = threadId();
    Word result;
    using One = Word (*)(Word);
    using Two = Word (*)(Word, Word);
    using Three = Word (*)(Word, Word, Word);
    switch (op) {
        case 4: result = reinterpret_cast<Three>(0x468FF0)(args[0], args[1], args[2]); break;
        case 5: result = reinterpret_cast<One>(0x474DA0)(args[0]); break;
        case 6: result = reinterpret_cast<One>(0x4236E0)(args[0]); break;
        case 7: result = reinterpret_cast<One>(0x531B80)(args[0]); break;
        case 10: result = reinterpret_cast<One>(0x516310)(args[0]); break;
        case 11: result = reinterpret_cast<Two>(0x4662B0)(args[0], args[1]); break;
        case 12: result = reinterpret_cast<Three>(0x42D370)(args[0], args[1], args[2]); break;
        case 13: result = reinterpret_cast<Two>(0x555E90)(args[0], args[1]); break;
        case 24: case 25:
            result=reinterpret_cast<Two>(op==24 ? 0x410ad0 : 0x44ec40)(1,args[1]);
            break;
        default: result = 0; break;
    }
    s.ownerThread = oldThread;
    return result;
}
} // namespace

extern "C" __attribute__((section(".entry"))) Word split_player_context(
    Word op, const Word* source) {
    switch (op) {
        case 0: return publish(source);
        case 1: return enterGuest();
        case 2: leaveGuest(); break;
        case 3:
            if (storage().initialized) releaseGuest();
            else {
                clearWords(&storage().shake[1],sizeof(Shake));
                clearWords(&storage().blur[1],sizeof(Blur));
            }
            break;
        case 27: worldShake(source); break;
        case 28: {
            // 575C47 reads the current camera's vision tracks. Updating the
            // host tracks here left the guest at the no-blend defaults.
            auto& s=storage();
            if (!s.ready || s.ownerThread) return 0;
            s.guest.at(0x984B78)=source[2];
            s.guest.at(refdef+0x58)=source[2];
            s.ownerThread=threadId();
            reinterpret_cast<void(*)(Word,Word*,Word)>(0x4A6FF0)(
                1,&s.guest.at(0x9A0AF8),source[2]);
            s.ownerThread=0;
            return 1;
        }
        case 24: case 25:
            if (!storage().ready || source[1]>=4) return 0;
            return nativeCallback(op,source);
        case 4: case 5: case 6: case 7: case 10: case 11: case 12: case 13:
            return nativeCallback(op, source);
        case 18: return publishLocalSeat(source);
        case 21: return bindEffectMix();
        case 26: {
            auto& s=storage();
            auto& cg=s.ownerThread==threadId() ? s.guest : host();
            return cg.at(predicted+0xc)&3;
        }
        case 20: {
            auto& s = storage();
            Cg& guest = s.guest;
            if (!s.ready) return 0;
            // The visibility pass precedes the first native guest camera.
            // Borrow the viewport and projection only, never the host eye.
            if (!guest.at(refdef + 8) || !guest.at(refdef + 0x14)) {
                if (!s.motion[1].count || !host().at(refdef + 8) || !host().at(refdef + 12) ||
                    !host().at(refdef + 0x14)) return 0;
                copyWords(&guest.at(refdef), &host().at(refdef), 0x18);
                const auto view = playerPose(&guest.at(predicted));
                prepareViewOrigin(guest, view);
                reinterpret_cast<void (*)(const float*, Word*)>(0x5281B0)(view.angles, &guest.at(refdef + 0x24));
            } else {
                bindGuestSkeletonOrigin(guest);
            }
            return reinterpret_cast<Word>(&guest.at(refdef));
        }
        case 19: {
            if (*source == 1) releaseGuestHands();
            else if (*source == 0)
                clearWords(storage().animationClock[0], sizeof(storage().animationClock[0]));
            break;
        }
        case 17: if (*source < 2) buildLocalCamera(*source); break;
        case 22: if (*source < 2) drawFirstPerson(source[0],source[1]); break;
        case 23: {
            // Feed the same fraction to the native animation blend at 5774C4,
            // before camera construction, without modifying the simulation.
            Storage& s = storage();
            const Word seat = s.ownerThread == threadId() ? 1u : 0u;
            Cg& cg = seat ? s.guest : host();
            if (source != &cg.at(predicted)) return source[0x338/4];
            return s.aim[seat].visual(source,cg.at(0x984B78));
        }
        case 16: {
            // 40CE3F advances one hand's DObj. Render frames alternate, and
            // snapshot callbacks can also reach this point at the same time.
            const Word seat = storage().ownerThread == threadId() ? 1u : 0u;
            Cg& cg = seat ? storage().guest : host();
            const Word frame = cg.at(0x984B74);
            if (!storage().ready || source[0] >= 2) return frame;
            const Word now = cg.at(0x984B78);
            auto& last = storage().animationClock[seat][source[0]];
            const void* object = reinterpret_cast<const void*>(source[1]);
            const Word elapsed = now - last.time;
            const bool continuous = last.object == object && elapsed <= 200u;
            last = {now, object};
            return continuous ? elapsed : frame;
        }
        case 8: initializeGuest(); storage().ownerThread = threadId(); break;
        case 14: {
            Storage& s = storage();
            if (!s.ready || s.ownerThread) return 0;
            copyWords(&s.guest.at(0x984B70), &host().at(0x984B70), 0x10);
            s.guest.at(0x99507C) = 0; // host clears its own transient at 42C40E
            s.presentation = 2; // Native effect update before shared frame services.
            s.ownerThread = threadId();
            return 1;
        }
        case 15: {
            Storage& s = storage();
            if (s.presentation == 2 && s.ownerThread == threadId()) {
                s.ownerThread = 0;
                s.presentation = 0;
            }
            break;
        }
    }
    return 0;
}
