#pragma once

namespace split_motion {
using Word = unsigned;
struct MotionSample {
    Word time;
    float origin[3];
    float eyeHeight;
    float angles[3];
    Word movement;
    Word linkedEntity;
    Word bobCycle;
    float velocity[3];
};
struct SeatMotion {
    MotionSample samples[4];
    Word count;
};

// Native 56B18D blends PS+338 between snapshots. Local play skips that
// path. Store two confirmed fractions independently from the walking cycle
// (aim also changes while standing still). Never extrapolate past a stop.
struct AimTrack {
    Word stamp, item, duration, valid;
    float from, to;

    void record(const Word* ps, bool continuous) {
        const Word selected = ps[(ps[0x334/4]&2 ? 0x324 : 0x330)/4];
        float fraction;
        __builtin_memcpy(&fraction,ps+0x338/4,4);
        if (!(fraction>=0 && fraction<=1)) { valid=0; return; }
        const Word delta = ps[0]-stamp;
        if (!valid || !continuous || selected!=item || delta>125) {
            from = fraction;
            duration = 0;
        } else if (delta) {
            from = to;
            duration = delta;
        }
        stamp = ps[0];
        item = selected;
        to = fraction;
        valid = 1;
    }

    Word visual(const Word* ps, Word now) const {
        const Word raw = ps[0x338/4];
        if (!valid || !duration || from==to || stamp!=ps[0] || ps[1]!=0 ||
            item!=ps[(ps[0x334/4]&2 ? 0x324 : 0x330)/4]) return raw;
        const int elapsed = static_cast<int>(now-stamp);
        if (elapsed>=static_cast<int>(duration)) return raw;
        const float phase = elapsed>0 ? static_cast<float>(elapsed)/duration : 0.0f;
        const float value = from+(to-from)*phase;
        Word bits;
        __builtin_memcpy(&bits,&value,4);
        return bits;
    }
};

// CG time advances on both passes. Each camera runs only once per pair.
// Keep the elapsed time exact for effects, and separately remove small
// alternating timestamp errors from the interpolation phase. No time debt
// is carried across pauses. Work in deltas so a long map keeps sub-ms precision.
struct ViewClock {
    Word stamp, samples;
    float period, phase;
    Word advance(Word now, Word nativeStep, bool continuous) {
        const Word dt=now-stamp;
        stamp=now;
        if (!continuous || !samples || dt>100) {
            samples=continuous ? 1 : 0;
            period=phase=0;
            return nativeStep;
        }
        if (!dt) return 0;
        const float step=static_cast<float>(dt);
        if (samples==1) {
            period=step;
            phase=0;
            samples=2;
            return dt;
        }
        // A late pair should not define the speed of the next few steps.
        // Bound its weight in the estimate only. Animation still gets dt.
        const float sample = step > period*1.85f ? period*1.85f :
                             step < period*0.5f ? period*0.5f : step;
        // Seed with the mean of the first four intervals so a short
        // first pass after a menu does not bias the walk for many frames.
        period+=(sample-period)*(samples<5 ? 1.0f/samples : 0.10f);
        if (samples<5) ++samples;
        if (samples==5 && (__builtin_fabsf(step-period)>1.0f || phase!=0)) {
            phase=(phase+period-step)*0.86f;
            const float limit=period<12.5f ? period*0.4f : 5.0f;
            // Keep extra headroom on approach to the newest physics tick.
            const float lead=limit<3.0f ? limit : 3.0f;
            if (phase>lead) phase=lead;
            if (phase< -limit) phase= -limit;
            if (__builtin_fabsf(phase)<0.12f) phase=0;
        }
        return dt;
    }
};

inline float readFloat(const Word* words, Word offset) {
    float value;
    __builtin_memcpy(&value, words + offset / 4, sizeof(value));
    return value;
}

inline MotionSample playerPose(const Word* ps) {
    MotionSample sample{};
    sample.time = ps[0];
    for (Word i = 0; i < 3; ++i) sample.origin[i] = readFloat(ps, 0x1C + 4 * i);
    for (Word i = 0; i < 3; ++i) sample.angles[i] = readFloat(ps, 0x10C + 4 * i);
    sample.eyeHeight = readFloat(ps, 0x11C);
    sample.movement = ps[1];
    sample.linkedEntity = ps[0x14 / 4] & 4 ? ps[0x19C / 4] : 0x7FF;
    sample.bobCycle = ps[0x18 / 4];
    for (Word i = 0; i < 3; ++i) sample.velocity[i] = readFloat(ps, 0x28 + 4 * i);
    return sample;
}

inline void recordMotion(SeatMotion& motion, const MotionSample& sample) {
    if (motion.count) {
        const auto& last = motion.samples[motion.count - 1];
        const Word elapsed = sample.time - last.time;
        float distanceSq = 0;
        for (Word i = 0; i < 3; ++i) {
            const float delta = sample.origin[i] - last.origin[i];
            distanceSq += delta * delta;
        }
        if (elapsed > 125 || !(distanceSq <= 128.0f * 128.0f) ||
            last.movement != sample.movement || last.linkedEntity != sample.linkedEntity) {
            motion.count = 0;
        } else if (!elapsed) {
            motion.samples[motion.count - 1] = sample;
            return;
        }
    }
    if (motion.count == 4) {
        for (Word i = 0; i < 3; ++i) motion.samples[i] = motion.samples[i + 1];
        --motion.count;
    }
    motion.samples[motion.count++] = sample;
}

// Use the measured velocities at both physics ticks to avoid a step in
// speed at each boundary. Keep tangents monotone so a wall stop cannot
// carry the eye outside the two positions accepted by local physics.
inline float interpolatePosition(float a, float b, float va, float vb, float seconds, float t) {
    const float distance = b - a;
    if (distance == 0 || (va == 0 && vb == 0)) return a + distance * t;
    const auto slope = [=](float v) {
        const float delta = v * seconds;
        if (!(delta * distance > 0)) return 0.0f;
        return __builtin_fabsf(delta) > 2 * __builtin_fabsf(distance) ? 2 * distance : delta;
    };
    return a + t * distance + t * (1 - t) *
        ((1 - t) * (slope(va) - distance) + t * (distance - slope(vb)));
}

inline MotionSample cameraMotion(const SeatMotion& motion, Word now, float phaseOffset=0) {
    const auto& last = motion.samples[motion.count - 1];
    // Local physics publishes at 50 ms intervals. Command timestamps can fall
    // on either side of the tick; reserve another 10 ms to avoid pausing at
    // the newest sample between two ordinary updates. This clock is visual only.
    const Word target = now - 60;
    if (static_cast<int>(target - last.time) + phaseOffset >= 0 || last.movement == 1 ||
        last.movement >= 4 || last.linkedEntity != 0x7FF)
        return last;
    for (Word i = 1; i < motion.count; ++i) {
        const auto& right = motion.samples[i];
        if (static_cast<int>(target - right.time) + phaseOffset > 0) continue;
        const auto& left = motion.samples[i - 1];
        const float offset = static_cast<int>(target - left.time) + phaseOffset;
        if (offset <= 0) return left;
        const float fraction = offset / (right.time - left.time);
        MotionSample result = left;
        const float seconds = (right.time - left.time) * 0.001f;
        for (Word axis = 0; axis < 3; ++axis) {
            result.origin[axis] = interpolatePosition(left.origin[axis], right.origin[axis],
                left.velocity[axis], right.velocity[axis], seconds, fraction);
            result.velocity[axis] += fraction * (right.velocity[axis] - left.velocity[axis]);
        }
        // 4B7C40 consumes the low byte as a cyclic phase. Preserve the
        // remaining bits and take the short path across 255 -> 0.
        const int phase = static_cast<int>((right.bobCycle - left.bobCycle + 128) & 255) - 128;
        const int advance = static_cast<int>(phase * fraction + (phase < 0 ? -0.5f : 0.5f));
        result.bobCycle = (last.bobCycle & ~255u) | ((left.bobCycle + advance) & 255);
        for (Word axis = 0; axis < 3; ++axis) {
            float delta = right.angles[axis] - left.angles[axis];
            if (delta > 180.0f) delta -= 360.0f;
            if (delta < -180.0f) delta += 360.0f;
            result.angles[axis] += fraction * delta;
        }
        result.eyeHeight += fraction * (right.eyeHeight - left.eyeHeight);
        return result;
    }
    return last;
}

// 57DE60 packs the two local look axes as 16-bit turns into each client's
// 64-entry command ring. Use only the rotation actually entered since the
// simulation consumed its command. No movement, events or inputs are replayed.
inline void applyLocalLook(MotionSample& view, const MotionSample& committed,
                           const Word* client, Word now) {
    if (committed.movement != 0 || committed.linkedEntity != 0x7FF) return;
    const Word head = client[0x1070 / 4];
    auto command = [client](Word index) { return client + 0x70 / 4 + (index & 63) * 16; };
    const Word* current = command(head);
    if (now - current[0] > 50 || current[0] - committed.time > 125) return;
    for (Word i = 0; i < 64; ++i) {
        const Word* accepted = command(head - i);
        if (accepted[0] != committed.time) continue;
        for (Word axis = 0; axis < 2; ++axis) {
            const Word turns = current[2 + axis] - accepted[2 + axis];
            const int delta = static_cast<int>((turns + 32768) & 65535) - 32768;
            float angle = committed.angles[axis] + delta * (360.0f / 65536.0f);
            if (angle > 180.0f) angle -= 360.0f;
            if (angle < -180.0f) angle += 360.0f;
            if (axis == 0 && (angle > 85 || angle < -85))
                angle = angle > 0 ? 85.0f : -85.0f;
            view.angles[axis] = angle;
        }
        return;
    }
}
} // namespace split_motion
