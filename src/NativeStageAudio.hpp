#pragma once

#include "RoarAudio.hpp"
#include "StagePaths.hpp"
#include "../include/GkJsonLite.hpp"
#include "NativeOctoDownload.hpp"

namespace GakuStage {
class NativeStageAudio {
    using Value = GakuMotion::jsonlite::Value;
    static Value Recipe(const std::filesystem::path& plugins, const std::string& stage, std::string_view version) {
        Value index;
        std::string error;
        const auto path = InstalledStagePath(plugins / L"GakuStage/NativeAudio.json",
            plugins / L"GakuStage.NativeAudio.json").u8string();
        if (!GakuMotion::jsonlite::ParseFile(std::string(path.begin(), path.end()), index, error)) return {};
        const auto key = version.empty() ? stage : stage + "-" + std::string(version);
        if (const auto* recipe = index.Find(key)) return *recipe;
        return {};
    }

public:
    static NativeOctoDownload::Ticket Download(UnityIl2CppBridge& il,
        const std::filesystem::path& plugins, const std::string& stage, std::string_view version) {
        const auto resource = Recipe(plugins, stage, version).StringPath("resource", "");
        if (!resource.starts_with("sud_music_live_") ||
            resource.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) return {};
        return NativeOctoDownload::Start(il, {resource + ".bundle"}, true);
    }

    static bool HasSource(const std::filesystem::path& plugins, const std::string& stage, std::string_view version) {
        return Recipe(plugins, stage, version).IsObject();
    }

    static bool Open(UnityIl2CppBridge& il, const std::filesystem::path& plugins, const std::string& stage,
                     std::string_view version, RoarAudio& output, GakuLogService* log) {
        const auto recipe = Recipe(plugins, stage, version);
        const auto resource = recipe.StringPath("resource", "");
        if (!resource.starts_with("sud_music_live_") ||
            resource.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) return false;
        const auto start = recipe.FloatPath("start", -1);
        const auto trim = recipe.FloatPath("clipIn", -1);
        const auto duration = recipe.FloatPath("duration", 0);
        const auto gain = recipe.FloatPath("gain", -1);
        if (!(start >= 0 && trim >= 0 && duration > 0 && duration <= 3600 && gain >= 0 && gain <= 1))
            return false;

        const auto openedAt = GetTickCount64();
        const auto name = resource + ".bundle";
        LiveBundleMountRunner loader;
        auto* bundle = loader.FindLoadedBundle(il, name);
        const bool owned = !bundle;
        const auto assets = StageAssetsPath(plugins);
        const auto legacyAssets = plugins / L"GakuStage.Assets";
        const auto cache = plugins.parent_path().parent_path() / L"octo" / L"v1" / L"400";
        const auto load = [&](const std::filesystem::path& file) -> void* {
            std::array<char, 7> signature{};
            std::ifstream input(file, std::ios::binary);
            if (!input.read(signature.data(), signature.size())) return nullptr;
            input.close();
            const auto utf8 = file.u8string();
            const std::string path(utf8.begin(), utf8.end());
            if (std::memcmp(signature.data(), "UnityFS", signature.size()) == 0) {
                auto* method = il.FindMethodWithParams(il.cAssetBundle, "LoadFromFile", 1, "String");
                void* args[]{il.stringNew(path.c_str())};
                return il.Invoke(method, nullptr, args);
            }
            void* result = nullptr;
            loader.OpenMaskedBundle(il, path, resource, &result);
            return result;
        };
        if (!bundle && !version.starts_with("ending-")) bundle = load(InstalledStagePath(assets / name, legacyAssets / name));
        if (!bundle) {
            if (const auto* locations = recipe.Find("locations"); locations && locations->IsArray()) {
                for (const auto& item : locations->arrayItems) {
                    const auto relative = item.StringPath("path", "");
                    const auto size = item.IntPath("size", 0);
                    if (relative.empty() || relative.front() == '/' || size <= 0 ||
                        relative.find_first_not_of("0123456789abcdefABCDEF/") != std::string::npos) continue;
                    const auto filename = std::filesystem::path(relative).filename();
                    for (const auto& path : {cache / relative, cache / (L"A" + filename.wstring()),
                                             assets / L"OctoRaw" / L"raw" / filename,
                                             legacyAssets / L"OctoRaw" / L"raw" / filename}) {
                        std::error_code error;
                        if (std::filesystem::file_size(path, error) != static_cast<uintmax_t>(size) || error) continue;
                        if ((bundle = load(path))) break;
                    }
                    if (bundle) break;
                }
            }
        }
        const bool success = bundle && output.OpenNative(il, bundle, owned, resource, start, trim, duration, gain);
        if (log && log->write) {
            const auto message = std::string(success ? "[GakuStage] Unity AudioClip ready: "
                                                    : "[GakuStage] Unity AudioClip unavailable: ") + resource +
                " openMs=" + std::to_string(GetTickCount64() - openedAt);
            log->write(log->context, success ? GAKU_LOG_INFO : GAKU_LOG_WARNING, message.c_str());
        }
        return success;
    }
};
}
