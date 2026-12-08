#pragma once
#include "../include/GkJsonLite.hpp"
#include <algorithm>
#include <array>
#include <string_view>
#include <utility>
#include <cmath>
#include <limits>

namespace GakuStage {

inline constexpr float sharedLiveReferenceScale = .8981f;

// Nominal Animator proportions from the local Stage character reference table.
inline float CharacterProportionReference(std::string_view character) {
    constexpr std::pair<std::string_view, float> references[]{
        {"amao", .916082f}, {"atbm", .995117f}, {"fktn", .914286f}, {"hkne", .971316f},
        {"hmsz", .935041f}, {"hrnm", .983441f}, {"hski", .890845f}, {"hume", .920573f},
        {"jsna", 1.001404f}, {"kcna", .859501f}, {"kllj", .939433f}, {"krnh", .911142f},
        {"nasr", .960988f}, {"shro", .929554f}, {"ssmk", .988830f}, {"ttmr", .949313f},
    };
    for (const auto& [id, scale] : references)
        if (character == id) return scale;
    return 0.f;
}

inline std::pair<std::string_view, float> SoloProportionReference(std::string_view stage) {
    constexpr std::string_view prefix = "env_3d_live_";
    if (!stage.starts_with(prefix)) return {};
    const auto key = stage.substr(prefix.size());
    if (key.size() < 8 || key[7] != '-' ||
        !std::all_of(key.begin() + 4, key.begin() + 7, [](char c) { return c >= '0' && c <= '9'; })) return {};
    const auto character = key.substr(0, 4);
    if (const float scale = CharacterProportionReference(character); scale > 0.f)
        return {character, scale};
    return {};
}

inline std::array<std::string_view, 3> UnitProportionCast(std::string_view stage) {
    // Slot order follows the original timeline's Actor_00 through Actor_02 motion references.
    if (stage == "env_3d_live_unit001-00-night") return {"hski", "fktn", "ttmr"};
    if (stage == "env_3d_live_unit002-00-night") return {"hume", "hmsz", "jsna"};
    if (stage == "env_3d_live_unit003-00-noon") return {"shro", "kcna"};
    if (stage == "env_3d_live_unit004-00-noon") return {"amao", "hrnm"};
    if (stage == "env_3d_live_unit005-00-noon") return {"kllj", "ssmk"};
    if (stage == "env_3d_live_unit006-00-noon") return {"amao", "atbm"};
    return {};
}

struct ActorProportion {
    int slot{-1};
    float referenceScale{};
    double start{}, end{std::numeric_limits<double>::infinity()}, fadeOut{}, fadeIn{};

    bool Ready() const { return slot >= 0; }
    bool WholePerformance() const { return start == 0. && std::isinf(end); }

    static ActorProportion Load(const GakuMotion::jsonlite::Value* source, int slotCount) {
        if (!source || !source->IsObject()) return {};
        const auto slot = source->IntPath("slot", -1);
        const auto scale = source->FloatPath("referenceScale", 0.f);
        const auto start = source->FloatPath("start", 0.f);
        const auto end = source->FloatPath("end", std::numeric_limits<float>::infinity());
        const auto fadeOut = source->FloatPath("fadeOut", 0.f);
        const auto fadeIn = source->FloatPath("fadeIn", 0.f);
        if (slot < 0 || slot >= slotCount || !(scale > 0.f && std::isfinite(scale)) ||
            !(start >= 0.f && std::isfinite(start) && end > start) ||
            !(fadeIn >= 0.f && fadeOut >= 0.f && std::isfinite(fadeIn + fadeOut) &&
                fadeIn + fadeOut <= end - start))
            return {};
        return {slot, scale, start, end, fadeOut, fadeIn};
    }

    float Weight(double seconds) const {
        if (!Ready() || !std::isfinite(seconds) || seconds < start || seconds >= end) return 0.f;
        double weight = 1.;
        if (fadeIn > 0. && seconds < start + fadeIn) weight = (seconds - start) / fadeIn;
        if (fadeOut > 0. && seconds > end - fadeOut) weight = (end - seconds) / fadeOut;
        const auto t = static_cast<float>(weight);
        return t * t * (3.f - 2.f * t);
    }

    float Factor(float actorHumanScale, float uncompensatedWorldScale, float weight) const {
        const float base = actorHumanScale * uncompensatedWorldScale;
        if (!(base > 0.f && std::isfinite(base)) || weight <= 0.f) return 1.f;
        const float ratio = referenceScale / base;
        if (!(ratio >= .25f && ratio <= 4.f)) return 1.f;
        return std::lerp(1.f, ratio, weight);
    }
};

}
