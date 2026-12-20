#pragma once
#include <string_view>
#include "GakuStageMotionInput.h"

namespace GakuStage {
struct PhotographyHandoff {
    GakuStageMotionInput sample{};
    const char* failure{};
    void Read(GakuStageMotionInputV1 service, int owner) {
        *this = {};
        if (!service.read) return;
        if (!service.read(&sample)) failure = "motion-read-failed";
        else if (sample.photography && sample.ownerScene && sample.ownerScene != owner)
            failure = "motion-owner-mismatch";
    }
    const char* Blocked(int background, int count) const {
        if (!background) return count > 1 ? "ambiguous-environment" : "missing-environment";
        return failure;
    }
};

struct RoomPair {
    int first{}, second{}, count{};
    void Add(int id) {
        if (++count == 1) first = id;
        if (count == 2) second = id;
    }
    static bool Variants(std::wstring_view a, std::wstring_view b) {
        const auto i = a.rfind(L'-');
        if (!a.starts_with(L"env_3d_adv_") || i == a.npos || i != b.rfind(L'-') ||
            a == b || a.substr(0,i) != b.substr(0,i)) return false;
        auto time = [](auto s) { return s == L"morning" || s == L"noon" || s == L"evening" || s == L"night"; };
        return time(a.substr(i+1)) && time(b.substr(i+1));
    }
    int Select(int active, int a, int b) const {
        // -1 unknown, 0 all objects inactive, 1 active
        if (count != 2) return 0;
        const int id = a == 1 && b == 0 ? first : b == 1 && a == 0 ? second : 0;
        return active && active != id ? 0 : id;
    }
};
}
