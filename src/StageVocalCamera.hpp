#pragma once
#include <algorithm>
#include <string_view>

namespace GakuStage {

inline bool IsStageVocalVersion(std::string_view version) {
    return version.empty() || (version.starts_with("vocal-") && version.size() == 10 &&
        std::all_of(version.begin() + 6, version.end(), [](char c) { return c >= 'a' && c <= 'z'; }));
}

// Only the singer may change. SwitchStageVocal also checks the actual timeline and duration.
inline bool CanSwitchStageVocal(std::string_view current, std::string_view target) {
    if (!current.starts_with("ending-")) return IsStageVocalVersion(target);
    constexpr size_t singer = sizeof("ending-001-") - 1;
    return target.size() == current.size() && target.size() > singer + 5 &&
        target.substr(0, singer) == current.substr(0, singer) &&
        target.substr(singer + 4) == current.substr(singer + 4) &&
        std::all_of(target.begin() + singer, target.begin() + singer + 4,
            [](char c) { return c >= 'a' && c <= 'z'; });
}

}
