// Distinct, trace-verified spawn selection and post-script relocation for local
// split-screen players (slot >= 1). Compiled as freestanding i686 flat binary.
using U32 = unsigned int;
using U8 = unsigned char;

struct TraceResult {
    float fraction;
    float normal[3];
    int surfaceFlags;
    int contents;
    const char* material;
    U32 hitType;
    unsigned short hitId;
    unsigned short modelIndex;
    unsigned short partName;
    unsigned short partGroup;
    U8 allsolid;
    U8 startsolid;
    U8 walkable;
    U8 pad;
    U32 reserved[5];
};
static_assert(__builtin_offsetof(TraceResult, allsolid) == 0x28);
static_assert(sizeof(TraceResult) == 64);

struct SpawnTelemetry {
    U32 relocatedMask;
    U32 relocatedCount;
    U32 lastSlot;
    float lastX;
    float lastY;
    float lastZ;
};
static_assert(sizeof(SpawnTelemetry) == 24);

namespace {

constexpr U32 G_ENTITIES_BASE = 0x1197AD8u;
constexpr U32 G_ENTITY_STRIDE = 0x270u;
constexpr U32 MAX_GENTITIES = 1024u;
constexpr U32 MAX_PLAYERS = 4u;
constexpr U32 LEVEL_TIME_ADDR = 0x1397F04u;
constexpr U32 LEVEL_MAXCLIENTS_ADDR = 0x1397EFCu;
constexpr U32 PLAYER_BOUNDS_ADDR = 0x870F60u;
constexpr U32 TRACE_MASK_PLAYER = 0x02810011u;

constexpr U32 ENT_OFF_LINKED = 0xB4u;
constexpr U32 ENT_OFF_ORIGIN = 0xECu;
constexpr U32 ENT_OFF_CLIENT = 0x10Cu;
constexpr U32 ENT_OFF_SENTIENT = 0x114u;
constexpr U32 ENT_OFF_HEALTH = 0x150u;
constexpr U32 ENT_OFF_TAGINFO = 0x1D4u;

constexpr U32 CLIENT_OFF_ORIGIN = 0x1Cu;
constexpr U32 SENTIENT_OFF_ORIGIN = 0x14u;

using TraceFn = void (__attribute__((cdecl)) *)(TraceResult*, const float*, const float*,
                                                const void*, int, int);
using EntityVecFn = void (__attribute__((cdecl)) *)(U8*, const float*);
using LinkFn = void (__attribute__((cdecl)) *)(U8*);

void zeroMem(U32* dst, U32 countWords) {
    for (U32 i = 0; i < countWords; ++i) {
        dst[i] = 0u;
    }
}

bool isFiniteFloat(float v) {
    return (v == v) && (v > -1e6f) && (v < 1e6f);
}

float absF(float v) {
    return v < 0.0f ? -v : v;
}

float sqrtApprox(float x) {
    if (x <= 0.0f) return 0.0f;
    float r = x;
    if (r < 1.0f) r = 1.0f;
    for (int i = 0; i < 10; ++i) {
        r = 0.5f * (r + x / r);
    }
    return r;
}

// Fast quadrant-accurate atan2 in degrees [-180, 180].
float atan2Deg(float y, float x) {
    constexpr float RAD_TO_DEG = 57.2957795f;
    if (absF(x) < 1e-4f && absF(y) < 1e-4f) return 0.0f;
    const float ax = absF(x);
    const float ay = absF(y);
    float a = 0.0f;
    float angleRad = 0.0f;
    if (ax >= ay) {
        a = ay / ax;
        const float a2 = a * a;
        angleRad = a * (0.9998660f + a2 * (-0.3302995f + a2 * (0.1801410f + a2 * (-0.0851330f + a2 * 0.0208351f))));
    } else {
        a = ax / ay;
        const float a2 = a * a;
        angleRad = 1.5707963f - a * (0.9998660f + a2 * (-0.3302995f + a2 * (0.1801410f + a2 * (-0.0851330f + a2 * 0.0208351f))));
    }
    if (x < 0.0f) angleRad = 3.14159265f - angleRad;
    if (y < 0.0f) angleRad = -angleRad;
    return angleRad * RAD_TO_DEG;
}

U8* entityPtr(U32 index) {
    return reinterpret_cast<U8*>(G_ENTITIES_BASE + index * G_ENTITY_STRIDE);
}

bool playerActive(U32 slot, float* outOrigin) {
    U8* ent = entityPtr(slot);
    const U32 client = *reinterpret_cast<const U32*>(ent + ENT_OFF_CLIENT);
    if (!client) return false;
    const float* org = reinterpret_cast<const float*>(ent + ENT_OFF_ORIGIN);
    if (!isFiniteFloat(org[0]) || !isFiniteFloat(org[1]) || !isFiniteFloat(org[2])) return false;
    outOrigin[0] = org[0];
    outOrigin[1] = org[1];
    outOrigin[2] = org[2];
    return true;
}

float dist2DSq(const float* a, const float* b) {
    const float dx = a[0] - b[0];
    const float dy = a[1] - b[1];
    return dx * dx + dy * dy;
}

bool farFromEarlierPlayers(U32 slot, const float* pos, float minDistSq) {
    float other[3];
    for (U32 k = 0; k < slot && k < MAX_PLAYERS; ++k) {
        if (!playerActive(k, other)) continue;
        if (dist2DSq(pos, other) < minDistSq) return false;
    }
    return true;
}

void runCapsuleTrace(TraceResult& tr, const float* start, const float* end, int passEnt) {
    zeroMem(reinterpret_cast<U32*>(&tr), sizeof(TraceResult) / 4u);
    const auto traceFn = reinterpret_cast<TraceFn>(0x484370u);
    const void* bounds = reinterpret_cast<const void*>(PLAYER_BOUNDS_ADDR);
    traceFn(&tr, start, end, bounds, passEnt, static_cast<int>(TRACE_MASK_PLAYER));
}

bool validateSpot(float x, float y, float refZ, int passEnt, float* outPos) {
    TraceResult tr;
    const float start[3] = {x, y, refZ + 64.0f};
    const float end[3] = {x, y, refZ - 256.0f};
    runCapsuleTrace(tr, start, end, passEnt);
    if (tr.allsolid || tr.startsolid || tr.fraction >= 0.99f || tr.fraction <= 0.01f) {
        return false;
    }
    if (tr.normal[2] < 0.72f) {
        return false;
    }
    const float floorZ = start[2] + (end[2] - start[2]) * tr.fraction + 2.0f;

    // Confirm standing capsule clearance from floorZ to floorZ + 4.
    const float standStart[3] = {x, y, floorZ};
    const float standEnd[3] = {x, y, floorZ + 4.0f};
    runCapsuleTrace(tr, standStart, standEnd, passEnt);
    if (tr.allsolid || tr.startsolid || tr.fraction < 1.0f) {
        return false;
    }

    // Require at least 2 horizontally open cardinal directions (48 units clear) so we don't spawn inside tight alcoves.
    static constexpr float cardinals[4][2] = {{48.0f, 0.0f}, {-48.0f, 0.0f}, {0.0f, 48.0f}, {0.0f, -48.0f}};
    int openDirs = 0;
    const float probeStart[3] = {x, y, floorZ + 8.0f};
    for (int d = 0; d < 4; ++d) {
        const float probeEnd[3] = {x + cardinals[d][0], y + cardinals[d][1], floorZ + 8.0f};
        runCapsuleTrace(tr, probeStart, probeEnd, passEnt);
        if (!tr.allsolid && !tr.startsolid && tr.fraction >= 0.85f) {
            ++openDirs;
        }
    }
    if (openDirs < 2) {
        return false;
    }

    outPos[0] = x;
    outPos[1] = y;
    outPos[2] = floorZ;
    return true;
}

bool pickDistinctSpawn(U32 slot, const float* fallbackOrigin, float* outOrigin, float* outAngles) {
    float p0[3] = {fallbackOrigin[0], fallbackOrigin[1], fallbackOrigin[2]};
    if (!playerActive(0u, p0)) {
        p0[0] = fallbackOrigin[0];
        p0[1] = fallbackOrigin[1];
        p0[2] = fallbackOrigin[2];
    }

    const int passEnt = static_cast<int>(slot);
    const float targetDist = 480.0f + static_cast<float>(slot - 1u) * 240.0f;
    const float minSepSq = 240.0f * 240.0f;

    // 8 compass unit vectors (precomputed to avoid sin/cos CRT helpers).
    static constexpr float dirs8[8][2] = {
        { 1.000f,  0.000f},
        { 0.707f,  0.707f},
        { 0.000f,  1.000f},
        {-0.707f,  0.707f},
        {-1.000f,  0.000f},
        {-0.707f, -0.707f},
        { 0.000f, -1.000f},
        { 0.707f, -0.707f},
    };

    // Pass 1: Score active map entities as spawn anchors in a healthy radius (300..1500 units).
    // Collect top 8 entity candidates closest to targetDist so we validate quickly with capsule traces.
    U32 bestEnts[8] = {};
    float bestScores[8] = {};
    U32 candCount = 0;

    for (U32 i = MAX_PLAYERS; i < MAX_GENTITIES; ++i) {
        const U8* e = entityPtr(i);
        if (!*reinterpret_cast<const U8*>(e + ENT_OFF_LINKED)) continue;
        const float* org = reinterpret_cast<const float*>(e + ENT_OFF_ORIGIN);
        if (!isFiniteFloat(org[0]) || !isFiniteFloat(org[1]) || !isFiniteFloat(org[2])) continue;
        if (absF(org[0]) < 1.0f && absF(org[1]) < 1.0f) continue;
        if (absF(org[2] - p0[2]) > 180.0f) continue;
        if (!farFromEarlierPlayers(slot, org, 280.0f * 280.0f)) continue;

        const float d = sqrtApprox(dist2DSq(org, p0));
        if (d < 300.0f || d > 1500.0f) continue;
        const float score = absF(d - targetDist);

        // Insert sorted into top 8.
        U32 posIdx = candCount < 8u ? candCount++ : 8u;
        if (posIdx == 8u && score >= bestScores[7]) continue;
        if (posIdx == 8u) posIdx = 7u;
        while (posIdx > 0u && score < bestScores[posIdx - 1u]) {
            bestScores[posIdx] = bestScores[posIdx - 1u];
            bestEnts[posIdx] = bestEnts[posIdx - 1u];
            --posIdx;
        }
        bestScores[posIdx] = score;
        bestEnts[posIdx] = i;
    }

    float candidate[3] = {};
    for (U32 c = 0; c < candCount; ++c) {
        const float* base = reinterpret_cast<const float*>(entityPtr(bestEnts[c]) + ENT_OFF_ORIGIN);
        for (U32 dIdx = 0; dIdx < 8u; ++dIdx) {
            const U32 dir = (dIdx + slot * 2u) & 7u;
            const float x = base[0] + dirs8[dir][0] * 72.0f;
            const float y = base[1] + dirs8[dir][1] * 72.0f;
            if (!validateSpot(x, y, base[2], passEnt, candidate)) continue;
            if (!farFromEarlierPlayers(slot, candidate, minSepSq)) continue;

            outOrigin[0] = candidate[0];
            outOrigin[1] = candidate[1];
            outOrigin[2] = candidate[2];
            outAngles[0] = 0.0f;
            outAngles[1] = atan2Deg(p0[1] - candidate[1], p0[0] - candidate[0]);
            outAngles[2] = 0.0f;
            return true;
        }
    }

    // Pass 2: Radial sweep directly from P1 / fallback origin across increasing rings.
    static constexpr float radii[5] = {320.0f, 440.0f, 560.0f, 260.0f, 680.0f};
    for (U32 rIdx = 0; rIdx < 5u; ++rIdx) {
        const float r = radii[rIdx];
        for (U32 dIdx = 0; dIdx < 8u; ++dIdx) {
            const U32 dir = (dIdx + (slot - 1u) * 2u + 3u) & 7u;
            const float x = p0[0] + dirs8[dir][0] * r;
            const float y = p0[1] + dirs8[dir][1] * r;
            if (!validateSpot(x, y, p0[2], passEnt, candidate)) continue;
            if (!farFromEarlierPlayers(slot, candidate, 220.0f * 220.0f)) continue;

            outOrigin[0] = candidate[0];
            outOrigin[1] = candidate[1];
            outOrigin[2] = candidate[2];
            outAngles[0] = 0.0f;
            outAngles[1] = atan2Deg(p0[1] - candidate[1], p0[0] - candidate[0]);
            outAngles[2] = 0.0f;
            return true;
        }
    }

    return false;
}

} // namespace

extern "C" __attribute__((section(".entry")))
void handle_split_spawn(U32 mode, U32 slot, float* origin, float* angles, SpawnTelemetry* telemetry) {
    if (slot == 0u || slot >= 32u || !telemetry) return;

    const U32 slotBit = 1u << slot;
    if (mode == 0u) {
        // Pre-spawn SelectSpawnPoint hook (called inside ClientSpawn).
        if (!origin || !angles) return;
        if (!farFromEarlierPlayers(slot, origin, 220.0f * 220.0f)) {
            float chosenOrg[3] = {origin[0], origin[1], origin[2]};
            float chosenAng[3] = {angles[0], angles[1], angles[2]};
            if (pickDistinctSpawn(slot, origin, chosenOrg, chosenAng)) {
                origin[0] = chosenOrg[0];
                origin[1] = chosenOrg[1];
                origin[2] = chosenOrg[2];
                angles[0] = chosenAng[0];
                angles[1] = chosenAng[1];
                angles[2] = chosenAng[2];
                ++telemetry->relocatedCount;
                telemetry->lastSlot = slot;
                telemetry->lastX = chosenOrg[0];
                telemetry->lastY = chosenOrg[1];
                telemetry->lastZ = chosenOrg[2];
            }
        }
        return;
    }

    if (mode == 1u) {
        // Post-script safeguard inside ClientEndFrame: Survival GSC uses setorigin to pull P2 to
        // info_player_start_soPlayer2 (48 units from P1) right after ClientSpawn. Wait until level
        // scripts settle and the player is unlinked from any descent tagInfo before separating.
        if ((telemetry->relocatedMask & slotBit) != 0u) return;
        const U32 maxClients = *reinterpret_cast<const U32*>(LEVEL_MAXCLIENTS_ADDR);
        if (slot >= maxClients) return;
        const U32 levelTime = *reinterpret_cast<const U32*>(LEVEL_TIME_ADDR);
        if (levelTime < 800u) return;

        U8* ent = entityPtr(slot);
        if (!*reinterpret_cast<const U8*>(ent + ENT_OFF_LINKED)) return;
        if (*reinterpret_cast<const U32*>(ent + ENT_OFF_TAGINFO) != 0u) return;
        if (*reinterpret_cast<const int*>(ent + ENT_OFF_HEALTH) <= 0) return;

        const U32 clientAddr = *reinterpret_cast<const U32*>(ent + ENT_OFF_CLIENT);
        if (!clientAddr) return;

        const float* curOrigin = reinterpret_cast<const float*>(ent + ENT_OFF_ORIGIN);
        if (!isFiniteFloat(curOrigin[0]) || !isFiniteFloat(curOrigin[1]) || !isFiniteFloat(curOrigin[2])) {
            return;
        }

        if (farFromEarlierPlayers(slot, curOrigin, 220.0f * 220.0f)) {
            telemetry->relocatedMask |= slotBit;
            return;
        }

        float chosenOrg[3] = {curOrigin[0], curOrigin[1], curOrigin[2]};
        float chosenAng[3] = {0.0f, 0.0f, 0.0f};
        if (pickDistinctSpawn(slot, curOrigin, chosenOrg, chosenAng)) {
            reinterpret_cast<EntityVecFn>(0x47EF00u)(ent, chosenOrg); // G_SetOrigin
            float* psOrigin = reinterpret_cast<float*>(clientAddr + CLIENT_OFF_ORIGIN);
            psOrigin[0] = chosenOrg[0];
            psOrigin[1] = chosenOrg[1];
            psOrigin[2] = chosenOrg[2];

            reinterpret_cast<EntityVecFn>(0x52B6B0u)(ent, chosenAng); // G_SetAngle
            reinterpret_cast<EntityVecFn>(0x5267A0u)(ent, chosenAng); // SetClientViewAngle

            const U32 sentientAddr = *reinterpret_cast<const U32*>(ent + ENT_OFF_SENTIENT);
            if (sentientAddr) {
                float* sentOrigin = reinterpret_cast<float*>(sentientAddr + SENTIENT_OFF_ORIGIN);
                sentOrigin[0] = chosenOrg[0];
                sentOrigin[1] = chosenOrg[1];
                sentOrigin[2] = chosenOrg[2];
            }

            reinterpret_cast<LinkFn>(0x46E650u)(ent); // SV_LinkEntity
            telemetry->relocatedMask |= slotBit;
            ++telemetry->relocatedCount;
            telemetry->lastSlot = slot;
            telemetry->lastX = chosenOrg[0];
            telemetry->lastY = chosenOrg[1];
            telemetry->lastZ = chosenOrg[2];
        } else if (levelTime > 5000u) {
            telemetry->relocatedMask |= slotBit;
        }
    }
}
