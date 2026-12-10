#pragma once
#include "StagePaths.hpp"

namespace GakuStage {
class NativeStageDownload {
    HANDLE process = nullptr;
    std::filesystem::path resultPath;
    std::string activeId;

    static std::wstring Quote(const std::filesystem::path& path) {
        return L"\"" + path.wstring() + L"\"";
    }

    static bool ReadJson(const std::filesystem::path& path, GakuMotion::jsonlite::Value& output) {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        const DWORD size = GetFileSize(file, nullptr);
        if (!size || size > 65536) {
            CloseHandle(file);
            return false;
        }
        std::string input(size, '\0');
        DWORD read = 0;
        const bool success = ReadFile(file, input.data(), size, &read, nullptr) != FALSE;
        CloseHandle(file);
        if (!success || read != size) return false;
        std::string error;
        return GakuMotion::jsonlite::ParseText(input, output, error) && output.IsObject();
    }

public:
    ~NativeStageDownload() { if (process) CloseHandle(process); }

    bool Start(const std::filesystem::path& assets, const std::string& id) {
        if (!id.starts_with("env_3d_live_") ||
            id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) return false;
        if (process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT) return false;
        if (process) CloseHandle(process);
        process = nullptr;
        const auto root = assets.parent_path();
        const auto plugins = root.filename() == L"GakuStage" ? root.parent_path() : root;
        const auto config = InstalledStagePath(StageConfigDirectory(plugins) / L"Downloader.json",
            plugins / L"GakuStage.Downloader.json");
        GakuMotion::jsonlite::Value settings;
        if (!ReadJson(config, settings)) return false;
        const auto path = [&settings](const char* key) {
            const auto value = settings.StringPath(key, "");
            return std::filesystem::path(std::u8string(value.begin(), value.end()));
        };
        const auto python = path("python");
        const auto worker = path("worker");
        resultPath = path("status");
        std::error_code ec;
        if (!python.is_absolute() || !worker.is_absolute() || !resultPath.is_absolute() ||
            !std::filesystem::is_regular_file(python, ec) || !std::filesystem::is_regular_file(worker, ec)) return false;

        auto command = Quote(python) + L" -X utf8 " + Quote(worker) + L" --stage " +
            std::wstring(id.begin(), id.end()) + L" --output " + Quote(assets) + L" --result " + Quote(resultPath);
        std::filesystem::remove(resultPath, ec);
        if (ec) return false;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(python.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, worker.parent_path().c_str(), &startup, &child)) return false;
        CloseHandle(child.hThread);
        process = child.hProcess;
        activeId = id;
        return true;
    }

    std::string Status() const {
        if (!process) return "{\"status\":\"idle\"}";
        GakuMotion::jsonlite::Value snapshot;
        const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
        ReadJson(resultPath, snapshot);
        auto state = snapshot.StringPath("status", "working");
        if (!running && state == "working") state = "failed";
        return "{\"id\":" + ExternalPackages::JsonString(activeId) +
            ",\"status\":" + ExternalPackages::JsonString(state) +
            ",\"done\":" + std::to_string(snapshot.IntPath("done", 0)) +
            ",\"total\":" + std::to_string(snapshot.IntPath("total", 0)) +
            ",\"message\":" + ExternalPackages::JsonString(snapshot.StringPath("message", "")) + "}";
    }
};
}
