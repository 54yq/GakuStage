#pragma once
#include "../include/GkJsonLite.hpp"
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace GakuStage {

struct NativeVocalPair {
    std::string authored;
    std::string singer;
};

// Legacy face entries name an asset copied from a singer package. Newer
// entries only carry a singer id: the id goes before the edition suffix.
inline NativeVocalPair NativeVocalNames(const GakuMotion::jsonlite::Value& profile,
                                       const GakuMotion::jsonlite::Value& row) {
    const auto valid = [](std::string_view name) {
        return !name.empty() && name.size() <= 180 &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == name.npos;
    };
    const auto character = row.StringPath("character", "");
    if (character.size() != 4 || !valid(character)) return {};
    auto original = row.StringPath("authoredMotion", "");
    auto singer = row.StringPath("asset", "");
    constexpr std::string_view alias = "gakustage_face_";
    if (singer.starts_with(alias)) singer.erase(0, alias.size());
    if (!original.empty() || !singer.empty()) {
        if (!valid(original) || !valid(singer) || !original.starts_with("mot_live_chr_") ||
            !singer.starts_with("mot_live_chr_")) return {};
        return {original, singer};
    }
    constexpr std::string_view prefix = "tln_live_", suffix = "-stage-performance.bundle";
    auto song = profile.StringPath("timeline", "");
    if (!song.starts_with(prefix) || !song.ends_with(suffix) ||
        song.size() <= prefix.size() + suffix.size() || row.IntPath("slot", -1) != 0) return {};
    song = song.substr(prefix.size(), song.size() - prefix.size() - suffix.size());
    if (song.starts_with("cmmn_")) song.erase(0, 5);
    if (!valid(song)) return {};
    original = "mot_live_chr_cmmn_" + song + "_00_in";
    auto at = song.find("-normal-");
    song.insert(at == song.npos ? song.size() : at, "-" + character);
    return {original, "mot_live_chr_cmmn_" + song + "_00_in"};
}

inline std::vector<std::string> NativeVocalSources(const GakuMotion::jsonlite::Value& profile) {
    std::vector<std::string> names;
    const auto* rows = profile.Find("actorFaceVariants");
    if (!rows || !rows->IsArray()) return names;
    for (const auto& row : rows->arrayItems) {
        auto source = NativeVocalNames(profile, row);
        if (!source.singer.empty() && std::find(names.begin(), names.end(), source.singer) == names.end())
            names.emplace_back(std::move(source.singer));
    }
    return names;
}

}
