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
};
struct SeatMotion {
    MotionSample samples[4];
    Word count;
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

inline MotionSample cameraMotion(const SeatMotion& motion, Word now) {
    const auto& last = motion.samples[motion.count - 1];
    // Local physics publishes at 50 ms intervals. Command timestamps can fall
    // on either side of the tick; reserve another 10 ms to avoid pausing at
    // the newest sample between two ordinary updates. This clock is visual only.
    const Word target = now - 60;
    if (static_cast<int>(target - last.time) >= 0 || last.movement == 1 ||
        last.movement >= 4 || last.linkedEntity != 0x7FF)
        return last;
    for (Word i = 1; i < motion.count; ++i) {
        const auto& right = motion.samples[i];
        if (static_cast<int>(target - right.time) > 0) continue;
        const auto& left = motion.samples[i - 1];
        const int offset = static_cast<int>(target - left.time);
        if (offset <= 0) return left;
        const float fraction = static_cast<float>(offset) / (right.time - left.time);
        MotionSample result = left;
        for (Word axis = 0; axis < 3; ++axis)
            result.origin[axis] += fraction * (right.origin[axis] - left.origin[axis]);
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
} // namespace split_motion
