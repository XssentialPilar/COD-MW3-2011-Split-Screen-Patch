// IW5SP uses one Miles decoder/transport per playing alias. Each split seat
// renders that source into its own speaker bus. Only the speaker gains are
// combined for the shared physical output, after both renders have finished.
#include "split_audio_layout.h"
using U = unsigned;
using F = float;
using Bits = unsigned __attribute__((may_alias));
constexpr U speakers = 18; // Native speaker map at 62D420 reserves 0x48 bytes.
struct Listener {
    F origin[3], axis[9], speed;
    U client, active;
};
struct Slot {
    Listener pose;
    U sequence;
};
struct Pair {
    Listener seats[2];
};
struct Bus {
    F levels[AUDIO_VOICES][speakers];
    void* handles[AUDIO_VOICES];
};
using Calculate = int(__stdcall*)(void*, F*, const F*, const F*, const F*, F, F, F, F, F, const F*,
                                  const F*, const F*, F);
struct Mixer {
    Pair pair[2];
    U generation;
    Calculate calculate;
    U resolved;
    Bus buses[2];
    void* checkedDriver;
    U outputChannels;
};
static_assert(AUDIO_RENDER_STATE + __builtin_offsetof(Mixer, generation) == AUDIO_GENERATION);
static_assert(sizeof(Slot) == 64 && AUDIO_RENDER_STATE + sizeof(Mixer) <= AUDIO_STORAGE_BYTES);
namespace {
auto& mixer() {
    return *reinterpret_cast<Mixer*>(SPATIAL_AUDIO_DATA + AUDIO_RENDER_STATE);
}
Slot& slot(U seat) {
    return reinterpret_cast<Slot*>(SPATIAL_AUDIO_DATA)[1 - seat];
}
F root(F x) {
    F y;
    asm("fsqrt" : "=t"(y) : "0"(x));
    return y;
}
F norm2(const F* v) {
    return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
}
F distance2(const Listener& l, const F* p) {
    F v[3];
    for (U i = 0; i < 3; ++i)
        v[i] = p[i] - l.origin[i];
    return norm2(v);
}
void publish(Slot& dst, const Listener& pose) {
    __atomic_add_fetch(&dst.sequence, 1u, __ATOMIC_ACQ_REL);
    for (U i = 0; i < sizeof(Listener) / 4; ++i)
        __atomic_store_n(reinterpret_cast<Bits*>(&dst.pose) + i, reinterpret_cast<const Bits*>(&pose)[i],
                         __ATOMIC_RELAXED);
    __atomic_add_fetch(&dst.sequence, 1u, __ATOMIC_RELEASE);
}
bool readSlot(const Slot& src, Listener& dst) {
    for (U retry = 0; retry < 3; ++retry) {
        U version = __atomic_load_n(&src.sequence, __ATOMIC_ACQUIRE);
        if (version & 1)
            continue;
        for (U i = 0; i < sizeof(Listener) / 4; ++i)
            reinterpret_cast<Bits*>(&dst)[i] =
                __atomic_load_n(reinterpret_cast<const Bits*>(&src.pose) + i, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (version == __atomic_load_n(&src.sequence, __ATOMIC_RELAXED))
            return dst.active != 0;
    }
    dst.active = 0;
    return false;
}
void simulationPose(Listener& out, U address, U seat) {
    const auto* ps = reinterpret_cast<const F*>(address);
    const auto* words = reinterpret_cast<const U*>(address);
    const F* base = ps + 0x1c / 4;
    F height = ps[0x11c / 4];
    U linked = words[0x19c / 4];
    if ((words[0x14 / 4] & 4) && linked < 0x7ff) {
        auto* entity = reinterpret_cast<const U*>(0x9ac010 + linked * 0x194);
        if (entity[0x17c / 4] & 1) {
            base = reinterpret_cast<const F*>(entity + 4);
            height = 0;
        }
    }
    __builtin_memcpy_inline(out.origin, base, 12);
    out.origin[2] += height;
    reinterpret_cast<void (*)(const F*, F*)>(0x5281b0)(ps + 0x10c / 4, out.axis);
    out.speed = root(norm2(ps + 0x28 / 4));
    out.client = seat;
    out.active = 1;
}
void publishPair(U host, U guest) {
    auto& m = mixer();
    U next = __atomic_load_n(&m.generation, __ATOMIC_RELAXED) + 1;
    if (!next)
        next = 2;
    Pair p;
    simulationPose(p.seats[0], host, 0);
    simulationPose(p.seats[1], guest, 1);
    for (U i = 0; i < sizeof(Pair) / 4; ++i)
        __atomic_store_n(reinterpret_cast<Bits*>(&m.pair[next & 1]) + i,
                         reinterpret_cast<const Bits*>(&p)[i], __ATOMIC_RELAXED);
    publish(slot(0), p.seats[0]);
    publish(slot(1), p.seats[1]);
    __atomic_store_n(&m.generation, next, __ATOMIC_RELEASE);
}
void listeners(Pair& p) {
    auto& m = mixer();
    for (U retry = 0; retry < 2; ++retry) {
        U version = __atomic_load_n(&m.generation, __ATOMIC_ACQUIRE);
        if (!version || !slot(1).pose.active)
            break;
        for (U i = 0; i < sizeof(Pair) / 4; ++i)
            reinterpret_cast<Bits*>(&p)[i] = __atomic_load_n(
                reinterpret_cast<const Bits*>(&m.pair[version & 1]) + i, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (version == __atomic_load_n(&m.generation, __ATOMIC_RELAXED))
            return;
    }
    readSlot(slot(0), p.seats[0]);
    readSlot(slot(1), p.seats[1]);
    if (!p.seats[0].active && !p.seats[1].active)
        __builtin_memcpy_inline(&p.seats[0], reinterpret_cast<const Listener*>(0x28168f8),
                                sizeof(Listener));
}
Calculate calculator(void* driver) {
    auto& m = mixer();
    if (driver != __atomic_load_n(&m.checkedDriver, __ATOMIC_ACQUIRE)) {
        using Configuration = void*(__stdcall*)(void*, U*, U*, F*, U*);
        U count = 0;
        reinterpret_cast<Configuration>(0x6d0e54)(driver, nullptr, &count, nullptr, nullptr);
        __atomic_store_n(&m.outputChannels, count, __ATOMIC_RELAXED);
        __atomic_store_n(&m.checkedDriver, driver, __ATOMIC_RELEASE);
    }
    U count = __atomic_load_n(&m.outputChannels, __ATOMIC_RELAXED);
    if (!count || count > speakers)
        return nullptr;
    if (!__atomic_load_n(&m.resolved, __ATOMIC_ACQUIRE)) {
        using Module = void*(__stdcall*)(const char*);
        using Proc = Calculate(__stdcall*)(void*, const char*);
        void* dll = (*reinterpret_cast<Module*>(0x7e21e8))("mss32.dll");
        if (dll) {
            auto fn = (*reinterpret_cast<Proc*>(0x7e228c))(dll, "_AIL_calculate_3D_channel_levels@56");
            __atomic_store_n(&m.calculate, fn, __ATOMIC_RELEASE);
            __atomic_store_n(&m.resolved, 1u, __ATOMIC_RELEASE);
        }
    }
    return __atomic_load_n(&m.calculate, __ATOMIC_ACQUIRE);
}
U ownerMask(U channel) {
    return channel < AUDIO_VOICES
               ? reinterpret_cast<const U*>(SPATIAL_AUDIO_DATA + AUDIO_LOCAL_FLAGS)[channel]
               : 0;
}
F curve(U channel, F distance, const U* start) {
    const U* c = reinterpret_cast<const U*>(0x2817f60 + channel * 0x10c);
    const auto* a = reinterpret_cast<const F*>(start ? start[0] : c[0xb0 / 4]);
    const auto* b = reinterpret_cast<const F*>(start ? start[1] : c[0xb4 / 4]);
    if (!a || !b)
        return 1 / (1 + distance / 256);
    const F mix = start ? reinterpret_cast<const F*>(start)[2] : reinterpret_cast<const F*>(c)[0xc0 / 4];
    const F near = a[0x30 / 4] + mix * (b[0x30 / 4] - a[0x30 / 4]);
    const F far = a[0x34 / 4] + mix * (b[0x34 / 4] - a[0x34 / 4]);
    U table = reinterpret_cast<const U*>(a)[0x5c / 4];
    return reinterpret_cast<F (*)(U, F, F, F)>(0x554840)(table, distance, near, far);
}
U renderSeat(const Listener& l, const F* origin, bool local, void* driver, Calculate calc, F* out) {
    F delta[3], relative[3];
    for (U i = 0; i < 3; ++i)
        delta[i] = origin[i] - l.origin[i];
    reinterpret_cast<void (*)(const F*, const F*, F*)>(0x442d30)(delta, l.axis, relative);
    // Miles is right/up/forward. Each listener has an independent basis.
    F p[3] = {-relative[1], relative[2], relative[0]};
    const F zero[3] = {}, forward[3] = {0, 0, 1}, up[3] = {0, 1, 0};
    if (local || norm2(p) < 0.000001f)
        __builtin_memcpy_inline(p, forward, sizeof(p));
    if (driver && calc) {
        // The game applies its alias distance curve separately. Calculate the
        // actual device speaker layout with unit distance and no extra rolloff.
        F inv = 1 / root(norm2(p));
        for (F& v : p)
            v *= inv;
        int n = calc(driver, out, p, forward, up, 360, 360, 1, 2, 1, zero, forward, up, 0);
        if (n > 0 && n <= static_cast<int>(speakers))
            return static_cast<U>(n);
    }
    F pan = p[0] / root(norm2(p));
    if (pan > 1)
        pan = 1;
    if (pan < -1)
        pan = -1;
    out[0] = root((1 - pan) * 0.5f);
    out[1] = root((1 + pan) * 0.5f);
    return 2;
}
void render(U channel, const F* origin, const Pair& p, bool stream, const U* start) {
    if (channel >= AUDIO_VOICES)
        return;
    void* sample = reinterpret_cast<void* const*>(0x1cd5bfc)[channel];
    if (sample && stream)
        sample = reinterpret_cast<void*(__stdcall*)(void*)>(0x6d0dbe)(sample);
    if (!sample)
        return;
    void* driver = *reinterpret_cast<void* const*>(0x1cd5bf8);
    auto calc = driver ? calculator(driver) : nullptr;
    auto& m = mixer();
    U count = 0, active = 0;
    F gains[2] = {};
    F power[speakers] = {};
    const U owners = ownerMask(channel);
    for (U seat = 0; seat < 2; ++seat) {
        const Listener& l = p.seats[seat];
        if (!l.active)
            continue;
        ++active;
        const bool local = (owners & (1u << seat)) != 0;
        gains[seat] = local ? 1 : curve(channel, root(distance2(l, origin)), start);
        F levels[speakers];
        count = renderSeat(l, origin, local, driver, calc, levels);
        Bus& bus = m.buses[seat];
        const bool continuing = !start && bus.handles[channel] == sample;
        for (U i = 0; i < count; ++i) {
            F gain = gains[seat] * levels[i];
            F& previous = bus.levels[channel][i];
            // A sub-perceptual dead band prevents distance jitter from
            // continuously reprogramming a stationary channel near crossover.
            F error = gain - previous;
            if (continuing && gain > 0 && previous > 0 && error < 0.00025f && error > -0.00025f)
                gain = previous;
            previous = gain;
            power[i] += gain * gain;
        }
        bus.handles[channel] = sample;
    }
    if (!active)
        return;
    // The engine has already attenuated to the louder seat. Normalize gain
    // before folding both independent speaker buses in the power domain.
    F peak = gains[0] > gains[1] ? gains[0] : gains[1];
    F out[speakers];
    for (U i = 0; i < count; ++i) {
        F gain = peak > 0 ? root(power[i] / active) / peak : 0;
        out[i] = gain > 1 ? 1 : gain;
    }
    reinterpret_cast<void(__stdcall*)(void*, const F*, U)>(0x6d0de2)(sample, out, count);
}
} // namespace
extern "C" __attribute__((section(".entry"))) U spatial_audio(U mode, U x, U y, U z) {
    if (mode == 9) {
        publishPair(x, y);
        return 1;
    }
    Pair p{};
    listeners(p);
    if (mode == 10) {
        if (!p.seats[1].active)
            return 0;
        __builtin_memcpy_inline(reinterpret_cast<void*>(y), p.seats[1].origin, 12);
        __builtin_memcpy_inline(reinterpret_cast<void*>(z), p.seats[1].axis, 36);
        return 1;
    }
    if (mode == 2 || mode == 3 || mode == 11) {
        render(x, reinterpret_cast<const F*>(y), p, mode == 3,
               mode == 11 ? reinterpret_cast<const U*>(z) : nullptr);
        return 1;
    }
    const auto* origin = reinterpret_cast<const F*>(x);
    F d[2];
    for (U i = 0; i < 2; ++i)
        d[i] = p.seats[i].active ? distance2(p.seats[i], origin) : 3.402823466e38f;
    U closest = d[1] < d[0];
    U offset = x - 0x2818024;
    bool local = offset < AUDIO_VOICES * 0x10c && offset % 0x10c == 0 && ownerMask(offset / 0x10c);
    F value = local ? 0 : d[closest];
    *reinterpret_cast<F*>(z) = mode == 8 ? p.seats[closest].speed : (mode == 6 ? root(value) : value);
    return 1;
}
