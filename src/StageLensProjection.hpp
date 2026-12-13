#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace GakuStage {
using StageProjection = std::array<float, 16>;

inline bool IsPerspectiveProjection(const StageProjection& projection) {
    return std::all_of(projection.begin(), projection.end(), [](float v) { return std::isfinite(v); }) &&
        projection[0] > 0.f && projection[5] > 0.f &&
        std::abs(projection[11] + 1.f) < 0.001f && std::abs(projection[15]) < 0.001f;
}

inline float CameraPresentationAspect(bool wideGate, bool rendersToTexture, float surfaceAspect,
                                      float screenAspect, float pixelAspect, float liveAspect) {
    if (wideGate && std::isfinite(liveAspect) && liveAspect > 0.f) return liveAspect;
    const auto valid = [](float value) { return std::isfinite(value) && value > 0.f; };
    if (rendersToTexture) {
        if (valid(surfaceAspect)) return surfaceAspect;
        if (valid(screenAspect)) return screenAspect;
    }
    return valid(pixelAspect) ? pixelAspect : screenAspect;
}

inline float LetterboxBarHeight(float outputAspect, float liveAspect) {
    if (!std::isfinite(outputAspect) || !std::isfinite(liveAspect) ||
        outputAspect <= 0.f || liveAspect <= outputAspect) return 0.f;
    return (1.f - outputAspect / liveAspect) * 0.5f;
}

inline float LiveVerticalFieldOfView(float focalLength, float sensorHeight, float fallback) {
    if (!std::isfinite(focalLength) || !std::isfinite(sensorHeight) || focalLength <= 0.f || sensorHeight <= 0.f)
        return fallback;
    const float degrees = 114.591559f * std::atan(sensorHeight / (2.f * focalLength));
    return degrees >= 1.f && degrees <= 170.f ? degrees : fallback;
}

inline float LiveHorizontalMagnification(float focalLength, float sensorHeight, float liveAspect) {
    if (!std::isfinite(focalLength) || !std::isfinite(sensorHeight) || !std::isfinite(liveAspect) ||
        focalLength <= 0.f || sensorHeight <= 0.f || liveAspect <= 0.f) return 0.f;
    return (2.f * focalLength / sensorHeight) / liveAspect;
}

// Unity exposes fieldOfView separately from a custom projection matrix.
inline float ProjectionVerticalDegrees(const StageProjection& projection) {
    if (!IsPerspectiveProjection(projection)) return 0.f;
    const float degrees = 114.591559f * std::atan(1.f / projection[5]);
    return degrees >= 1.f && degrees <= 179.f ? degrees : 0.f;
}

inline bool SetHorizontalFraming(StageProjection& projection, float horizontal, float outputAspect) {
    if (!IsPerspectiveProjection(projection) || !std::isfinite(horizontal) || !std::isfinite(outputAspect) ||
        horizontal <= 0.f || outputAspect <= 0.f) return false;
    const auto originalAspect = projection[5] / projection[0];
    const auto verticalShiftFit = outputAspect / originalAspect;
    // Match the Live 16:9 correction: preserve the width and add vertical coverage.
    projection[0] = horizontal;
    projection[5] = horizontal * outputAspect;
    projection[9] *= verticalShiftFit;
    projection[13] *= verticalShiftFit;
    return IsPerspectiveProjection(projection);
}
}
