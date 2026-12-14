#pragma once
#include "../include/GkJsonLite.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace GakuStage {
inline constexpr size_t nativeActorSlots = 3;
using ActorSlotSwitches = std::array<bool, nativeActorSlots>;
inline constexpr ActorSlotSwitches allActorSlotsEnabled{true, true, true};
struct PerformerPlacement {
    std::array<float, 3> offset{};
    float yaw{};
    bool followLayout = true;
    bool operator==(const PerformerPlacement&) const = default;
};

class AuthoredScalarCurve {
    using Key = std::array<double, 5>;
    std::vector<Key> keys;
public:
    bool Load(const GakuMotion::jsonlite::Value* values) {
        keys.clear();
        if (!values || !values->IsArray() || !values->Size() || values->Size() > 10000) return false;
        std::vector<Key> curve;
        for (const auto& raw : values->arrayItems) {
            if (!raw.IsArray() || raw.Size() != 5) return false;
            Key key{};
            for (size_t n = 0; n < key.size(); ++n) {
                key[n] = raw.arrayItems[n].AsDouble(NAN);
                if (!std::isfinite(key[n])) return false;
            }
            if (curve.empty() ? key[0] != 0 : key[0] <= curve.back()[0]) return false;
            curve.push_back(key);
        }
        keys = std::move(curve);
        return true;
    }

    bool HasKeys() const { return !keys.empty(); }
    double EndTime() const { return keys.empty() ? 0.0 : keys.back()[0]; }
    bool FindFirstTimeAtLeast(float minValue, double& outTime) const {
        for (const auto& key : keys) {
            if (Sample(key[0]) >= minValue) {
                outTime = key[0];
                return true;
            }
        }
        return false;
    }
    float Sample(double seconds) const {
        if (keys.empty() || !std::isfinite(seconds)) return 0;
        const double time = std::clamp(seconds, 0.0, keys.back()[0]);
        const auto it = std::upper_bound(keys.begin(), keys.end(), time,
            [](double t, const Key& key) { return t < key[0]; });
        const auto& key = *std::prev(it);
        const double t = time - key[0];
        return static_cast<float>(((key[1] * t + key[2]) * t + key[3]) * t + key[4]);
    }
};

class ActorLayout {
    using Curves = std::array<AuthoredScalarCurve, 6>;
    std::array<Curves, nativeActorSlots> slots;
public:
    void Load(const GakuMotion::jsonlite::Value* source) {
        slots = {};
        if (!source || !source->IsArray() || source->Size() > slots.size()) return;
        for (size_t i = 0; i < source->Size(); ++i) {
            const auto& row = source->arrayItems[i];
            if (!row.IsArray() || row.Size() != slots[i].size()) continue;
            Curves curves;
            bool valid = true;
            for (size_t channel = 0; valid && channel < curves.size(); ++channel)
                valid = curves[channel].Load(row.At(channel));
            if (valid) slots[i] = std::move(curves);
        }
    }

    bool Has(size_t slot) const { return slot < slots.size() && slots[slot][0].HasKeys(); }

    std::array<float, 6> Sample(size_t slot, double seconds) const {
        std::array<float, 6> result{};
        if (!Has(slot)) return result;
        for (size_t i = 0; i < result.size(); ++i) result[i] = slots[slot][i].Sample(seconds);
        return result;
    }

    bool FindFirstAboveFloor(size_t slot, float minY, std::array<float, 6>& outValues) const {
        if (!Has(slot)) return false;
        double time = 0.0;
        if (!slots[slot][1].FindFirstTimeAtLeast(minY, time)) return false;
        outValues = Sample(slot, time);
        return std::isfinite(outValues[0]) && std::isfinite(outValues[1]) && std::isfinite(outValues[2]);
    }
};

inline std::array<float, 4> StageEulerDegreesToQuaternion(const std::array<float, 3>& deg) {
    constexpr double kDegToHalfRad = 3.14159265358979323846 / 360.0;
    const double hx = static_cast<double>(deg[0]) * kDegToHalfRad;
    const double hy = static_cast<double>(deg[1]) * kDegToHalfRad;
    const double hz = static_cast<double>(deg[2]) * kDegToHalfRad;
    const double cx = std::cos(hx), sx = std::sin(hx);
    const double cy = std::cos(hy), sy = std::sin(hy);
    const double cz = std::cos(hz), sz = std::sin(hz);
    const double x = cy * sx * cz + sy * cx * sz;
    const double y = sy * cx * cz - cy * sx * sz;
    const double z = cy * cx * sz - sy * sx * cz;
    const double w = cy * cx * cz + sy * sx * sz;
    const double n = std::sqrt(x * x + y * y + z * z + w * w);
    if (!(n > 1e-8) || !std::isfinite(n)) return {0.f, 0.f, 0.f, 1.f};
    return {
        static_cast<float>(x / n),
        static_cast<float>(y / n),
        static_cast<float>(z / n),
        static_cast<float>(w / n),
    };
}
}
