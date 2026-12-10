// IW5SP 1.9 SP, x86. The host cg is constructed by the game. The guest cg
// lives at a stable address for the entire map, including both snapshot buffers
// and the mutable XAnim definitions referenced by its two first-person trees.
using Word = unsigned;
using Byte = unsigned char;
static_assert(sizeof(void*) == 4);

#include "split_local_motion.hpp"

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
};
static_assert(sizeof(Cg) == cgBytes && sizeof(Hand) == 0x14);
static_assert(__builtin_offsetof(Storage, ownerThread) == 0x388D4);
static_assert(__builtin_offsetof(Storage, presentation) == 0x388E0);
static_assert(__builtin_offsetof(Storage, motion) == 0x38908);
static_assert(sizeof(Storage) == 0x38B98);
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
    copyWords(&g.at(predicted), source, psBytes);
    recordMotion(s.motion[1], playerPose(source));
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
    const MotionSample display = cameraMotion(s.bodyMotion[seat], host().at(0x984B78));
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

void buildLocalCamera(Word seat) {
    Storage& s = storage();
    Cg& cg = seat ? s.guest : host();
    const auto build = reinterpret_cast<void (*)(Word)>(0x575830);
    const SeatMotion& motion = s.motion[seat];
    if (!motion.count) { build(seat); return; }
    const MotionSample view = cameraMotion(motion, cg.at(0x984B78));
    Word* ps = &cg.at(predicted);
    const MotionSample saved = playerPose(ps);
    __builtin_memcpy(ps + 0x1C/4, view.origin, sizeof(view.origin));
    __builtin_memcpy(ps + 0x11C/4, &view.eyeHeight, 4);
    __builtin_memcpy(ps + 0x10C/4, view.angles, sizeof(view.angles));
    prepareViewOrigin(cg, view);
    build(seat);
    __builtin_memcpy(ps + 0x1C/4, saved.origin, sizeof(saved.origin));
    __builtin_memcpy(ps + 0x11C/4, &saved.eyeHeight, 4);
    __builtin_memcpy(ps + 0x10C/4, saved.angles, sizeof(saved.angles));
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
    prepareViewOrigin(g, cameraMotion(s.motion[1], g.at(0x984B78)));
    s.sceneRef = reinterpret_cast<Word>(&g.at(refdef));
    s.presentation = 1;
    s.ownerThread = threadId();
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
        case 3: if (storage().initialized)
                    releaseGuest();
                break;
        case 4: case 5: case 6: case 7: case 10: case 11: case 12: case 13:
            return nativeCallback(op, source);
        case 18: return publishLocalSeat(source);
        case 20: {
            Cg& guest = storage().guest;
            if (!storage().ready || !guest.at(refdef + 8)) return 0;
            bindGuestSkeletonOrigin(guest);
            return reinterpret_cast<Word>(&guest.at(refdef));
        }
        case 19: {
            if (*source == 1) releaseGuestHands();
            else if (*source == 0)
                clearWords(storage().animationClock[0], sizeof(storage().animationClock[0]));
            break;
        }
        case 17: if (*source < 2) buildLocalCamera(*source); break;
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
