#pragma once
#include "StageMath.hpp"
#include <cstdint>
#include <array>
#include <span>

namespace GakuStage::source_vmd
{
    using KineTexture::Quaternion;
    using KineTexture::Vector3;

    struct BoneKey
    {
        uint32_t frame;
        Vector3 position;
        Quaternion rotation;
        std::array<uint8_t, 16> interpolation;
    };

    inline float Interpolate(float progress, const std::array<uint8_t, 16>& values, size_t channel)
    {
        const auto cubic = [](float t, uint8_t a, uint8_t b) {
            const float u = 1.f - t;
            return (3.f*u*u*t*a + 3.f*u*t*t*b) / 127.f + t*t*t;
        };
        float lower = 0.f, upper = 1.f;
        for (int i = 0; i < 18; ++i)
        {
            const float t = (lower + upper) * 0.5f;
            if (cubic(t, values[channel], values[channel+8]) < progress) lower = t;
            else upper = t;
        }
        return cubic((lower+upper)*0.5f, values[channel+4], values[channel+12]);
    }

    inline BoneKey Sample(std::span<const BoneKey> keys, float frame)
    {
        const auto next = std::upper_bound(keys.begin(), keys.end(), frame,
            [](float t, const BoneKey& key) { return t < key.frame; });
        if (next == keys.begin()) return keys.front();
        const auto& previous = *(next - 1);
        if (next == keys.end() || frame == previous.frame) return previous;
        const float t = (frame - previous.frame) / (next->frame - previous.frame);
        const auto& curve = next->interpolation;
        return {previous.frame,
            {std::lerp(previous.position.x, next->position.x, Interpolate(t, curve, 0)),
             std::lerp(previous.position.y, next->position.y, Interpolate(t, curve, 1)),
             std::lerp(previous.position.z, next->position.z, Interpolate(t, curve, 2))},
            Quaternion::Slerp(previous.rotation, next->rotation, Interpolate(t, curve, 3)), {}};
    }

}
