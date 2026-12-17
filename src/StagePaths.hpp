#pragma once

#include <filesystem>

namespace GakuStage {
inline std::filesystem::path InstalledStagePath(const std::filesystem::path& preferred,
                                                const std::filesystem::path& legacy) {
    std::error_code error;
    if (std::filesystem::exists(preferred, error)) return preferred;
    error.clear();
    return std::filesystem::exists(legacy, error) ? legacy : preferred;
}

inline std::filesystem::path StageAssetsPath(const std::filesystem::path& plugins) {
    return InstalledStagePath(plugins / L"GakuStage/Assets", plugins / L"GakuStage.Assets");
}

// An explicit setting takes priority. Empty means use the legacy PATH lookup.
inline std::string StageFfmpegPath(const std::filesystem::path& plugins,const std::string& configured) {
    if(!configured.empty() || plugins.empty())return configured;
    const auto exe=plugins/L"GakuStage/Tools/FFmpeg/ffmpeg.exe";
    std::error_code ec;
    if(!std::filesystem::is_regular_file(exe,ec))return {};
    const auto path=exe.u8string();
    return {path.begin(),path.end()};
}

inline std::filesystem::path StageConfigDirectory(const std::filesystem::path& plugins) {
    return plugins.parent_path() / L"Configs/gakustage";
}
}
