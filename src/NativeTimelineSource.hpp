#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>

namespace GakuStage {
// Logical keys are still used to find profiles, dependencies and translated lyrics.
// No logical Stage path is an acceptable substitute for a native source.
struct NativeTimelineSource {
    struct Asset {
        std::string name, path;
        bool masked{};
    };
    Asset timeline;
    std::vector<Asset> extra;

    static bool Ordinary(std::string_view logical) {
        return logical.ends_with("-stage-performance.bundle") &&
               logical.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")
                   == std::string_view::npos;
    }
    static bool Replaced(std::string_view name) {
        return name.starts_with("gakustage_face_") || name.starts_with("gakustage_rig_") ||
               name.starts_with("gakustage_no_tongue_") || name.ends_with("-stage-props.bundle");
    }
    static std::string OriginalProp(std::string name) {
        constexpr std::string_view suffix = "-stage-props.bundle";
        if (!name.ends_with(suffix)) return {};
        name.resize(name.size()-suffix.size());
        return name + ".bundle";
    }
    const Asset* Find(std::string_view key) const {
        for (const auto& dep : extra) if (dep.name == key) return &dep;
        return nullptr;
    }
};
}
