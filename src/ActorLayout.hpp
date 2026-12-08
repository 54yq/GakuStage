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
};
}
