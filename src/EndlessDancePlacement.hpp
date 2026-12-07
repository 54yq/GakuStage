#pragma once
#include <algorithm>
#include <cmath>

#include "EndlessDanceBodyHeight.hpp"
#include "EndlessDanceReturnSeats.hpp"

namespace GakuStage {

inline float EndlessDanceSeatBodyY(double seconds) {
    if (!(seconds >= 0. && seconds < 5.4)) {
        const double frame = seconds * 30.;
        for (const auto& window : endlessDanceReturnSeats) {
            if (!(frame >= window.start && frame < window.end)) continue;
            const int last = window.end - window.start - 1;
            const double local = std::min(frame - window.start, double(last));
            const auto index = static_cast<int>(local);
            return std::lerp(endlessDanceReturnSeatBodyY[window.offset + index],
                endlessDanceReturnSeatBodyY[window.offset + std::min(index + 1, last)],
                static_cast<float>(local - index));
        }
        return NAN;
    }
    // Body translation Y from native slot 0, opening clip b_000.
    constexpr float keys[][5]{
        {0.00000000f, 0.00096541f, -0.00084342f, 0.00054359f, 2.90843987f},
        {1.16666675f, 0.00422273f, -0.00500178f, 0.00251770f, 2.90945911f},
        {2.10000014f, -1.83643997f, 0.27327651f, 0.00421644f, 2.91088510f},
        {2.23333335f, 1.06532216f, -0.39478108f, -0.02085318f, 2.91195250f},
        {2.50000024f, -0.26321441f, 0.10850418f, -0.00413413f, 2.89851999f},
        {2.70000005f, 0.00899077f, -0.00579032f, 0.00768183f, 2.89992762f},
        {3.13333344f, 0.04403671f, 0.04407640f, 0.00772835f, 2.90290070f},
        {3.46666694f, 0.08342123f, 0.05918252f, 0.05179154f, 2.91200519f},
        {3.63333344f, -1.05017459f, 0.09125787f, 0.07847078f, 2.92266726f},
        {3.80000019f, 0.29251963f, -0.17374340f, 0.02137544f, 2.93341875f},
        {4.06666708f, 0.00644437f, 0.01401302f, -0.00888348f, 2.93231082f},
        {4.50000000f, -0.03792887f, 0.00717569f, 0.00689144f, 2.93161702f},
        {4.66666698f, 0.f, 0.f, 0.f, 2.93278933f},
    };
    // b_001 holds the same seat until the 5.4-second cut to the next position.
    if (seconds >= 4.7) return 2.93294f;
    const float* key = keys[0];
    for (const auto& candidate : keys) {
        if (candidate[0] > seconds) break;
        key = candidate;
    }
    const auto t = static_cast<float>(seconds - key[0]);
    return ((key[1] * t + key[2]) * t + key[3]) * t + key[4];
}

inline float EndlessDanceSeatPelvisTarget(float bodyY, double seconds) {
    // The top face of Geo_stage_frameobject0's lower rail under the opening
    // actor. The pelvis clearance is calibrated from the captured opening poses
    // at the original motion's reference scale, not from the clothing mesh.
    constexpr float frameRailTop = 2.39358f;
    constexpr float referenceClearance = 0.18142f;
    float referenceBodyY = 2.90843987f;
    const double frame = seconds * 30.;
    for (const auto& window : endlessDanceReturnSeats) {
        if (frame >= window.start && frame < window.end)
            referenceBodyY = endlessDanceReturnSeatBodyY[window.offset];
    }
    return frameRailTop + referenceClearance + 0.90f * (bodyY - referenceBodyY);
}

inline float EndlessDanceSeatCorrection(float bodyY, float relativePelvisY, double seconds, float targetBias = 0.f) {
    const auto correction = EndlessDanceSeatPelvisTarget(bodyY, seconds) + targetBias - relativePelvisY;
    // Ignore millimetre-scale variation on an already aligned body.
    constexpr float tolerance = .008f;
    constexpr float fullCorrection = .020f;
    const float magnitude = std::abs(correction);
    if (!std::isfinite(magnitude) || magnitude > .40f || magnitude <= tolerance) return 0.f;
    const float weight = std::min((magnitude - tolerance) / (fullCorrection - tolerance), 1.f);
    return correction * weight;
}

inline float EndlessDanceVerticalCorrection(double seconds, float actorScale) {
    if (!std::isfinite(seconds) || !std::isfinite(actorScale) || actorScale <= 0.f)
        return 0.f;
    const double frame = seconds * 30.;
    for (const auto& window : endlessDanceHeightWindows) {
        if (frame < window.start) break;
        if (frame >= window.end) continue;
        const double local = std::min(frame - window.start, double(window.count - 1));
        const int index = static_cast<int>(local);
        const float bodyY = std::lerp(endlessDanceBodyHeight[window.offset + index],
            endlessDanceBodyHeight[window.offset + std::min(index + 1, window.count - 1)],
            static_cast<float>(local - index));
        // The original unscaled Move X/Z channels and the Humanoid translation
        // agree at about 0.90 avatar scale. Only correct the large stage travel,
        // fading to native retargeting as a shot returns to ordinary body heights.
        constexpr float authoredScale = 0.90f;
        const float weight = std::clamp((-bodyY - 4.f) / 4.f, 0.f, 1.f);
        return bodyY * (authoredScale - actorScale) * weight * weight * (3.f - 2.f * weight);
    }
    return 0.f;
}

}
