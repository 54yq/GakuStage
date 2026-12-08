#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace GakuStage {

using EndlessDanceLeg = std::array<std::array<float, 3>, 4>;

inline bool EndlessDanceLateRailShot(double seconds) {
    return seconds >= 2683. / 30. && seconds < 92.5;
}

inline float EndlessDanceRailOverlap(const EndlessDanceLeg& leg, float pitch) {
    // Measured bounds of the lower horizontal rail on Geo_stage_frameobject0.
    constexpr std::array<float, 3> lower{-0.494758f, 2.378853f, -8.42146f};
    constexpr std::array<float, 3> upper{0.494760f, 2.393579f, -8.04810f};
    const auto& pivot = leg[0];
    auto posed = leg;
    const float cosine = std::cos(pitch);
    const float sine = std::sin(pitch);
    for (auto& joint : posed) {
        const float y = joint[1] - pivot[1];
        const float z = joint[2] - pivot[2];
        joint[1] = pivot[1] + y * cosine - z * sine;
        joint[2] = pivot[2] + y * sine + z * cosine;
    }
    // Allow the seated upper thigh to touch the rail.
    for (size_t axis = 0; axis < pivot.size(); ++axis)
        posed[0][axis] = std::lerp(pivot[axis], posed[1][axis], 0.40f);
    float overlap = 0.f;
    for (size_t i = 0; i + 1 < leg.size(); ++i) {
        std::array<float, 3> delta{};
        float lengthSquared = 0.f;
        for (size_t axis = 0; axis < delta.size(); ++axis) {
            delta[axis] = posed[i + 1][axis] - posed[i][axis];
            lengthSquared += delta[axis] * delta[axis];
        }
        const float length = std::sqrt(lengthSquared);
        if (length < 0.001f) continue;
        const float radius = std::clamp(length * (i == 0 ? 0.17f : 0.10f), 0.018f, 0.045f);
        float enter = 0.f, exit = 1.f;
        for (size_t axis = 0; axis < delta.size(); ++axis) {
            const float lo = lower[axis] - radius - posed[i][axis];
            const float hi = upper[axis] + radius - posed[i][axis];
            if (std::abs(delta[axis]) < 1e-6f) {
                if (lo > 0.f || hi < 0.f) { exit = 0.f; break; }
                continue;
            }
            const float first = lo / delta[axis];
            const float second = hi / delta[axis];
            const auto [a, b] = std::minmax(first, second);
            enter = std::max(enter, a);
            exit = std::min(exit, b);
        }
        overlap += length * std::max(0.f, exit - enter);
    }
    return overlap;
}

inline float EndlessDanceRailPitch(const EndlessDanceLeg& leg) {
    for (const auto& joint : leg)
        for (float coordinate : joint)
            if (!std::isfinite(coordinate)) return 0.f;
    const float initial = EndlessDanceRailOverlap(leg, 0.f);
    if (initial < 0.008f) return 0.f;
    float best = initial;
    float result = 0.f;
    constexpr float halfDegree = 0.00872664626f;
    for (int step = 1; step <= 36; ++step) {
        // Prefer bringing the leg forward when both directions clear the rail equally.
        for (float direction : {-1.f, 1.f}) {
            const float pitch = direction * step * halfDegree;
            const float overlap = EndlessDanceRailOverlap(leg, pitch);
            if (overlap <= 0.002f) return pitch;
            if (best - overlap >= 0.002f) {
                best = overlap;
                result = pitch;
            }
        }
    }
    return best < initial * 0.7f ? result : 0.f;
}

inline bool EndlessDanceLateStairShot(double seconds) {
    return seconds >= 92.5 && seconds < 98.8;
}

inline float EndlessDanceStairTread(float x, float z) {
    // Horizontal faces of Geo_stairs1 in stage coordinates, including its landing.
    if (!(z >= -0.49787f && z <= 0.50213f && x >= -13.99475f && x < -1.91695f))
        return NAN;
    if (x < -9.19475f) {
        const float step = (x + 13.99475f) / 0.30f;
        return -38.f + 0.25f * std::floor(step);
    }
    if (x < -6.75221f) return -34.f;
    const float step = (x + 6.75221f) / 0.30f;
    return -33.75f + 0.25f * std::min(15.f, std::floor(step));
}

inline float EndlessDanceLateFootSurface(float x, float z) {
    const auto tread = EndlessDanceStairTread(x, z);
    if (std::isfinite(tread)) return tread;
    // The foot insert before the staircase crosses Geo_outside_floor0 beside the stairwell.
    if (x >= -16.15405f && x <= -12.f && z >= 0.50215f && z <= 4.f)
        return -38.25f;
    return NAN;
}

inline float EndlessDanceStairLift(const EndlessDanceLeg& leg) {
    float correction = 0.f;
    for (size_t i = 2; i < leg.size(); ++i) {
        const auto& point = leg[i];
        if (!std::isfinite(point[1])) continue;
        const float tread = EndlessDanceLateFootSurface(point[0], point[2]);
        if (std::isfinite(tread)) correction = std::max(correction, tread + 0.028f - point[1]);
    }
    return correction > 0.012f && correction < 0.22f ? correction : 0.f;
}

using EndlessDanceJoint = std::array<float, 3>;
inline EndlessDanceJoint LegDifference(const EndlessDanceJoint& a, const EndlessDanceJoint& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

inline float LegDot(const EndlessDanceJoint& a, const EndlessDanceJoint& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline bool SolveTwoBoneBend(const EndlessDanceLeg& leg, const EndlessDanceJoint& ankle,
                             EndlessDanceJoint& knee) {
    auto upper = LegDifference(leg[1], leg[0]);
    const auto lower = LegDifference(leg[2], leg[1]);
    auto axis = LegDifference(ankle, leg[0]);
    const float a2 = LegDot(upper, upper), b2 = LegDot(lower, lower);
    const float distance = std::sqrt(LegDot(axis, axis));
    if (!std::isfinite(distance) || distance < 0.001f) return false;
    for (float& v : axis) v /= distance;
    const float projection = LegDot(upper, axis);
    for (size_t i = 0; i < axis.size(); ++i) upper[i] -= axis[i] * projection;
    const float bend = std::sqrt(LegDot(upper, upper));
    const float along = (a2 - b2 + distance * distance) / (2.f * distance);
    const float side2 = a2 - along * along;
    if (!std::isfinite(bend) || bend < 0.001f || side2 <= 0.f) return false;
    const float side = std::sqrt(side2);
    for (size_t i = 0; i < knee.size(); ++i)
        knee[i] = leg[0][i] + axis[i] * along + upper[i] * (side / bend);
    return true;
}

inline bool EndlessDanceRaisedKnee(const EndlessDanceLeg& leg, float lift,
                                  EndlessDanceJoint& knee, EndlessDanceJoint& ankle) {
    ankle = leg[2];
    ankle[1] += lift;
    return SolveTwoBoneBend(leg, ankle, knee);
}

}
