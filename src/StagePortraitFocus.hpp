#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>
#include <string_view>

namespace GakuStage {
using FocusPoint = std::array<float, 3>;

inline bool FiniteFocusPoint(const FocusPoint& p) {
    return std::all_of(p.begin(), p.end(), [](float v) { return std::isfinite(v); });
}

inline FocusPoint FocusDelta(const FocusPoint& a, const FocusPoint& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

inline float FocusDot(const FocusPoint& a, const FocusPoint& b) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

inline std::wstring FocusPathToken(std::wstring_view name) {
    std::wstring result;
    for (wchar_t ch : name) {
        if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
        if (ch != L'_' && ch != L'-' && ch != L' ') result.push_back(ch);
    }
    return result;
}

inline bool StagePortraitMarkerPath(std::span<const std::wstring> path) {
    if (path.size() < 2) return false;
    const auto root = FocusPathToken(path[0]);
    const auto parent = FocusPathToken(path[1]);
    const bool postEffect = root == L"posteffect" &&
        (parent.starts_with(L"dof") || parent.starts_with(L"focus") || parent == L"forcuspoint");
    const bool focusRoot = root == L"focustarget" || root == L"doftarget" ||
        (root == L"target" && parent.starts_with(L"targetcameracut"));
    if (!postEffect && !focusRoot) return false;
    for (const auto& part : path) {
        const auto token = FocusPathToken(part);
        for (const auto* clue : {L"hand", L"foot", L"prop", L"mirror", L"screen", L"light", L"floor", L"mic", L"virtualactor"})
            if (token.find(clue) != std::wstring::npos) return false;
    }
    return true;
}

struct PortraitFocusCamera {
    FocusPoint position, right, up, forward;
    float focalLength, sensorHeight, aspect;
};

inline float StagePortraitFocusWeight(const PortraitFocusCamera& camera, const FocusPoint& marker,
                                       const FocusPoint& face, const FocusPoint& leftHand,
                                       const FocusPoint& rightHand) {
    if (!(camera.focalLength >= 75.f && camera.sensorHeight > 0.f && camera.aspect > 0.f) ||
        !FiniteFocusPoint(marker) || !FiniteFocusPoint(face)) return 0.f;
    const auto authored = FocusDelta(marker, camera.position);
    const auto actor = FocusDelta(face, camera.position);
    const float depth = FocusDot(authored, camera.forward), faceDepth = FocusDot(actor, camera.forward);
    const float height = depth * camera.sensorHeight / (2.f * camera.focalLength);
    if (!(depth > .1f && faceDepth > .1f && height > .012f && height < .63f)) return 0.f;
    const float faceHeight = faceDepth * camera.sensorHeight / (2.f * camera.focalLength);
    const auto screenEdge = [&](const FocusPoint& p, float halfHeight) {
        return std::max(std::abs(FocusDot(p, camera.up)) / halfHeight,
            std::abs(FocusDot(p, camera.right)) / (halfHeight * camera.aspect));
    };
    const float edge = std::max(screenEdge(actor, faceHeight), screenEdge(authored, height));
    const auto shift = FocusDelta(face, marker);
    const float horizontal = std::hypot(shift[0], shift[2]);
    const float vertical = std::abs(shift[1]);
    const float longitudinal = std::abs(depth - faceDepth);
    const float eyeDistance = std::sqrt(FocusDot(shift, shift));
    for (const auto& hand : {leftHand, rightHand}) {
        if (!FiniteFocusPoint(hand)) continue;
        const auto v = FocusDelta(hand, marker);
        const float distance = std::sqrt(FocusDot(v, v));
        if (distance < .14f && distance + .04f < eyeDistance) return 0.f;
    }
    const auto taper = [](float value, float inner, float outer) {
        const float w = std::clamp((outer - value) / (outer - inner), 0.f, 1.f);
        return w*w*(3.f - 2.f*w);
    };
    return taper(horizontal, .13f, .24f) * taper(vertical, .24f, .40f) *
           taper(longitudinal, .16f, .28f) * taper(edge, .85f, 1.10f) * taper(height, .45f, .63f);
}
}
