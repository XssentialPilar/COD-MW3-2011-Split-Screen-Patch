// Dual-camera 3D spatial audio & universal aspect-ratio 2D HUD module for IW5SP.
// Freestanding x86 component (zero CRT dependencies, zero relocations).

using U32 = unsigned int;
using U8 = unsigned char;

// Matches IW5SP g_snd.listeners[0] layout at 0x28168f8 (0x3C = 60 bytes)
struct SoundListener {
    float origin[3];    // +0x00
    float axis[9];      // +0x0c (3x3 row-major)
    float velocityLen;  // +0x30
    int clientNum;      // +0x34
    U8 active;          // +0x38
    U8 pad[3];          // +0x39
};
static_assert(sizeof(SoundListener) == 0x3C);

// Exact IW5SP ScreenPlacement layout at 0xb4dc90 / 0xb4dd70 (0x6C = 108 bytes).
// CRITICAL: 0xb4dcfc (+0x6c from 0xb4dc90) is dvar_t* safeArea_horizontal! Never write past +0x68!
struct ScreenPlacement {
    float scaleVirtualToReal[2];   // +0x00
    float scaleVirtualToFull[2];   // +0x08
    float scaleRealToVirtual[2];   // +0x10
    float realViewportBase[2];     // +0x18
    float realViewportSize[2];     // +0x20
    float realViewableMin[2];      // +0x28
    float realViewableMax[2];      // +0x30
    float virtualViewableMin[2];   // +0x38
    float virtualViewableMax[2];   // +0x40
    float realTweakableMin[2];     // +0x48
    float realTweakableMax[2];     // +0x50
    float virtualTweakableMin[2];  // +0x58
    float virtualTweakableMax[2];  // +0x60
    float subScreenLeft;           // +0x68
};
static_assert(sizeof(ScreenPlacement) == 0x6C);

namespace {

constexpr U32 STOCK_LISTENER_ADDR = 0x28168F8u;
constexpr U32 STOCK_MILES_SAMPLES_ADDR = 0x1CD5BFCu;
constexpr U32 STOCK_MATRIX_TRANSPOSE_VEC = 0x442D30u;
constexpr U32 STOCK_AIL_SET_3D_POS = 0x6D0DB8u;
constexpr U32 STOCK_AIL_SAMPLE_HANDLE = 0x6D0DBEu;

float distSq3(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0];
    const float dy = a[1] - b[1];
    const float dz = a[2] - b[2];
    return dx * dx + dy * dy + dz * dz;
}

float sqrtF32(float x) {
    if (x <= 0.0f) return 0.0f;
    float res;
    __asm__("fsqrt" : "=t"(res) : "0"(x));
    return res;
}

const SoundListener* chooseNearestListener(const float origin[3], const SoundListener* guest) {
    const auto* primary = reinterpret_cast<const SoundListener*>(STOCK_LISTENER_ADDR);
    if (!guest || !guest->active) return primary;
    if (!primary->active) return guest;
    const float d0 = distSq3(origin, primary->origin);
    const float d1 = distSq3(origin, guest->origin);
    return (d1 < d0) ? guest : primary;
}

void updateGuestListener(SoundListener* guest, const float* viewOrg, const float* viewAxis) {
    if (!guest || !viewOrg || !viewAxis) return;
    for (int i = 0; i < 3; ++i) guest->origin[i] = viewOrg[i];
    for (int i = 0; i < 9; ++i) guest->axis[i] = viewAxis[i];
    guest->velocityLen = 0.0f;
    guest->clientNum = 1;
    guest->active = 1u;
}

float nearestListenerDistSq(const float* origin, const SoundListener* guest) {
    const auto* primary = reinterpret_cast<const SoundListener*>(STOCK_LISTENER_ADDR);
    float best = 3.402823466e+38f;
    if (primary->active) {
        best = distSq3(origin, primary->origin);
    }
    if (guest && guest->active) {
        const float d1 = distSq3(origin, guest->origin);
        if (d1 < best) best = d1;
    }
    return best;
}

void updateMiles3DPosition(U32 channelIdx, const float* soundOrigin, const SoundListener* guest, bool viaHandle) {
    const SoundListener* listener = chooseNearestListener(soundOrigin, guest);
    float delta[3] = {
        soundOrigin[0] - listener->origin[0],
        soundOrigin[1] - listener->origin[1],
        soundOrigin[2] - listener->origin[2]
    };
    float local[3] = {0.0f, 0.0f, 0.0f};
    using MatrixXform = void (__cdecl *)(const float*, const float*, float*);
    reinterpret_cast<MatrixXform>(STOCK_MATRIX_TRANSPOSE_VEC)(delta, listener->axis, local);

    const auto* samples = reinterpret_cast<void* const*>(STOCK_MILES_SAMPLES_ADDR);
    void* sample = samples[channelIdx];
    if (!sample) return;
    if (viaHandle) {
        using Get3D = void* (__attribute__((stdcall)) *)(void*);
        sample = reinterpret_cast<Get3D>(STOCK_AIL_SAMPLE_HANDLE)(sample);
        if (!sample) return;
    }
    // Miles 3D coordinates match stock IW5SP (0x4c7346 / 0x47fda6): (-local[1], local[0], local[2])
    using Set3DPos = void (__attribute__((stdcall)) *)(void*, float, float, float);
    reinterpret_cast<Set3DPos>(STOCK_AIL_SET_3D_POS)(sample, -local[1], local[0], local[2]);
}

void setDockedPlacement(ScreenPlacement* sp, float realW, float realH,
                        float sx, float sy, float marginFracX, float marginFracY) {
    sp->scaleVirtualToReal[0] = sx;
    sp->scaleVirtualToReal[1] = sy;
    sp->scaleRealToVirtual[0] = 1.0f / sx;
    sp->scaleRealToVirtual[1] = 1.0f / sy;

    sp->scaleVirtualToFull[0] = realW / 640.0f;
    sp->scaleVirtualToFull[1] = realH / 480.0f;

    sp->subScreenLeft = (realW - 640.0f * sx) * 0.5f;

    const float marginX = realW * marginFracX;
    const float marginY = realH * marginFracY;
    const float rMinX = marginX;
    const float rMinY = marginY;
    const float rMaxX = realW - marginX;
    const float rMaxY = realH - marginY;

    sp->realViewableMin[0] = rMinX;
    sp->realViewableMin[1] = rMinY;
    sp->realViewableMax[0] = rMaxX;
    sp->realViewableMax[1] = rMaxY;
    sp->realTweakableMin[0] = rMinX;
    sp->realTweakableMin[1] = rMinY;
    sp->realTweakableMax[0] = rMaxX;
    sp->realTweakableMax[1] = rMaxY;

    const float vMinX = rMinX * sp->scaleRealToVirtual[0];
    const float vMinY = rMinY * sp->scaleRealToVirtual[1];
    const float vMaxX = rMaxX * sp->scaleRealToVirtual[0];
    const float vMaxY = rMaxY * sp->scaleRealToVirtual[1];

    sp->virtualViewableMin[0] = vMinX;
    sp->virtualViewableMin[1] = vMinY;
    sp->virtualViewableMax[0] = vMaxX;
    sp->virtualViewableMax[1] = vMaxY;
    sp->virtualTweakableMin[0] = vMinX;
    sp->virtualTweakableMin[1] = vMinY;
    sp->virtualTweakableMax[0] = vMaxX;
    sp->virtualTweakableMax[1] = vMaxY;
}

// Universal 2D aspect-ratio viewport for ALL menus, Solo, Campaign, and non-split overlays.
// Guarantees 1:1 square UI/HUD proportions across 4:3, 5:4, 16:10, 16:9, 21:9, 32:9, and ANY ratio.
void applyUniversal2DViewport(ScreenPlacement* sp) {
    if (!sp) return;
    const float realW = sp->realViewportSize[0];
    const float realH = sp->realViewportSize[1];
    if (realW < 64.0f || realH < 64.0f) return;

    const float sX = realW / 640.0f;
    const float sY = realH / 480.0f;
    const float s = (sX < sY) ? sX : sY;
    setDockedPlacement(sp, realW, realH, s, s, 0.015f, 0.015f);
}

// Universal aspect-ratio 2D HUD adapter for 2:1 horizontal split-screen:
// Guarantees exact 1:1 physical square aspect ratio across ANY monitor/window ratio,
// anchors edge/corner HUD elements cleanly to half-screen boundaries (zero floating widgets),
// and boosts HUD readability cleanly without clipping vertical elements.
void applyUniversalSplitHud(ScreenPlacement* sp, bool isFullPlacement) {
    if (!sp) return;
    const float realW = sp->realViewportSize[0];
    const float realH = sp->realViewportSize[1];
    if (realW < 64.0f || realH < 64.0f) return;

    const float baseSy = realH / 480.0f;
    float boost = isFullPlacement ? 1.0f : 1.14f;
    const float maxBoostForWidth = (realW * 0.96f) / (320.0f * baseSy);
    if (maxBoostForWidth < boost) boost = maxBoostForWidth;
    if (boost < 0.60f) boost = 0.60f;

    const float sy = baseSy * boost;
    // Exact 1:1 physical squareness after 2:1 vertical squash onto top/bottom split half: sx = 0.5 * sy
    const float sx = 0.5f * sy;
    setDockedPlacement(sp, realW, realH, sx, sy, 0.015f, 0.018f);
}

} // namespace

// Mode dispatcher:
//   mode 0: updateGuestListener(guest=arg0, viewOrg=arg1, viewAxis=arg2)
//   mode 1: nearestListenerDistSq(origin=arg0, guest=arg1) -> writes float to *reinterpret_cast<float*>(arg2)
//   mode 2: updateMiles3DPosition(channelIdx=arg0, soundOrigin=arg1, guest=arg2, viaHandle=false)  [0x4c72f0]
//   mode 3: updateMiles3DPosition(channelIdx=arg0, soundOrigin=arg1, guest=arg2, viaHandle=true)   [0x47fd40]
//   mode 4: applyUniversalSplitHud(sp=arg0, isFullPlacement=(arg1 != 0))
//   mode 5: applyUniversal2DViewport(sp=arg0)
//   mode 6: nearestListenerDist(origin=arg0, guest=arg1) -> writes float to *reinterpret_cast<float*>(arg2)
extern "C" __attribute__((section(".entry")))
void handle_audio_hud(U32 mode, U32 arg0, U32 arg1, U32 arg2) {
    if (mode == 0u) {
        updateGuestListener(reinterpret_cast<SoundListener*>(arg0),
                            reinterpret_cast<const float*>(arg1),
                            reinterpret_cast<const float*>(arg2));
    } else if (mode == 1u) {
        const float dSq = nearestListenerDistSq(reinterpret_cast<const float*>(arg0),
                                                 reinterpret_cast<const SoundListener*>(arg1));
        *reinterpret_cast<float*>(arg2) = dSq;
    } else if (mode == 2u) {
        updateMiles3DPosition(arg0, reinterpret_cast<const float*>(arg1),
                              reinterpret_cast<const SoundListener*>(arg2), false);
    } else if (mode == 3u) {
        updateMiles3DPosition(arg0, reinterpret_cast<const float*>(arg1),
                              reinterpret_cast<const SoundListener*>(arg2), true);
    } else if (mode == 4u) {
        applyUniversalSplitHud(reinterpret_cast<ScreenPlacement*>(arg0), arg1 != 0u);
    } else if (mode == 5u) {
        applyUniversal2DViewport(reinterpret_cast<ScreenPlacement*>(arg0));
    } else if (mode == 6u) {
        const float dSq = nearestListenerDistSq(reinterpret_cast<const float*>(arg0),
                                                 reinterpret_cast<const SoundListener*>(arg1));
        *reinterpret_cast<float*>(arg2) = sqrtF32(dSq);
    }
}
