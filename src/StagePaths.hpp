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

inline std::filesystem::path StageConfigDirectory(const std::filesystem::path& plugins) {
    return plugins.parent_path() / L"Configs/gakustage";
}
}
