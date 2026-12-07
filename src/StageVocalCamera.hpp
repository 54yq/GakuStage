#pragma once
#include <algorithm>
#include <string_view>

namespace GakuStage {

inline bool IsStageVocalVersion(std::string_view version) {
    return version.empty() || (version.starts_with("vocal-") && version.size() == 10 &&
        std::all_of(version.begin() + 6, version.end(), [](char c) { return c >= 'a' && c <= 'z'; }));
}

}
