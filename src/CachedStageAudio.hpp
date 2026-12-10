#pragma once
#include "StagePaths.hpp"

#include <windows.h>
#include <array>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace GakuStage {
class CachedStageAudio {
    HANDLE process = nullptr;
    HANDLE pipe = nullptr;
    std::string wav;
    ULONGLONG deadline = 0;

    static std::wstring Quote(const std::filesystem::path& path) {
        return L"\"" + path.wstring() + L"\"";
    }

    static bool ReadSettings(const std::filesystem::path& plugins, GakuMotion::jsonlite::Value& settings) {
        std::string error;
        const auto config = InstalledStagePath(StageConfigDirectory(plugins) / L"AudioCache.json",
            plugins / L"GakuStage.AudioCache.json").u8string();
        return GakuMotion::jsonlite::ParseFile(std::string(config.begin(), config.end()), settings, error);
    }

    static const GakuMotion::jsonlite::Value* FindSource(const GakuMotion::jsonlite::Value* stages,
        const std::string& stage, std::string_view version) {
        const auto* source = stages ? stages->Find(stage) : nullptr;
        if (!source) return nullptr;
        if (!version.empty()) {
            const auto* versions = source->Find("versions");
            source = versions ? versions->Find(std::string(version)) : nullptr;
        }
        if (!source) return nullptr;
        const auto validKey = [](const std::string& value, std::string_view prefix) {
            return value.starts_with(prefix) &&
                value.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos;
        };
        return validKey(source->StringPath("timeline", ""), "tln_live_") &&
            validKey(source->StringPath("audioResource", ""), "sud_music_live_") ? source : nullptr;
    }

    static const GakuMotion::jsonlite::Value* ResolveSource(const std::filesystem::path& plugins,
        const GakuMotion::jsonlite::Value& settings, GakuMotion::jsonlite::Value& recipes,
        const std::string& stage, std::string_view version) {
        if (const auto* local = FindSource(settings.Find("stages"), stage, version)) return local;
        std::string error;
        const auto path = InstalledStagePath(plugins / L"GakuStage/AudioRecipes.json",
            plugins / L"GakuStage.AudioRecipes.json").u8string();
        if (!GakuMotion::jsonlite::ParseFile(std::string(path.begin(), path.end()), recipes, error)) return nullptr;
        return FindSource(&recipes, stage, version);
    }

public:
    enum class Result { Pending, Failed, Ready };

    ~CachedStageAudio() { Cancel(); }

    void Cancel() {
        if (pipe) CloseHandle(pipe);
        if (process) {
            if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT) TerminateProcess(process, 1);
            CloseHandle(process);
        }
        pipe = process = nullptr;
        std::string{}.swap(wav);
    }

    static bool HasSource(const std::filesystem::path& plugins, const std::string& stage,
                          std::string_view version) {
        GakuMotion::jsonlite::Value settings, recipes;
        return ReadSettings(plugins, settings) && ResolveSource(plugins, settings, recipes, stage, version);
    }

    bool Start(const std::filesystem::path& plugins, const std::string& stage, float duration, std::string_view version = {}) {
        Cancel();
        GakuMotion::jsonlite::Value settings, recipes;
        if (!ReadSettings(plugins, settings)) return false;
        const auto* source = ResolveSource(plugins, settings, recipes, stage, version);
        if (!source) return false;
        const auto timeline = source->StringPath("timeline", "");
        const auto audio = source->StringPath("audioResource", "");
        const auto getPath = [&settings](const char* key) {
            const auto value = settings.StringPath(key, "");
            return std::filesystem::path(std::u8string(value.begin(), value.end()));
        };
        const auto python = getPath("python");
        const auto worker = getPath("worker");
        const auto catalog = getPath("catalog");
        std::error_code ec;
        for (const auto& path : {python, worker, catalog})
            if (!path.is_absolute() || !std::filesystem::is_regular_file(path, ec)) return false;

        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE output = nullptr;
        if (!CreatePipe(&pipe, &output, &inherit, 128 * 1024)) return false;
        if (!SetHandleInformation(pipe, HANDLE_FLAG_INHERIT, 0)) {
            CloseHandle(output);
            Cancel();
            return false;
        }
        HANDLE sink = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (sink == INVALID_HANDLE_VALUE) {
            CloseHandle(output);
            Cancel();
            return false;
        }
        const auto cache = plugins.parent_path().parent_path() / L"octo" / L"v1" / L"400";
        auto command = Quote(python) + L" -B -X utf8 " + Quote(worker) + L" --cache " + Quote(cache) +
            L" --catalog " + Quote(catalog) + L" --timeline " + std::wstring(timeline.begin(), timeline.end()) +
            L" --audio-resource " + std::wstring(audio.begin(), audio.end()) +
            L" --duration " + std::to_wstring(duration);
        if (source->BoolPath("vocalOverride", false)) command += L" --vocal-override";
        const bool fetchMissing = source->BoolPath("fetchMissing", false);
        if (fetchMissing) command += L" --fetch-missing";
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = startup.StartupInfo.hStdError = sink;
        startup.StartupInfo.hStdOutput = output;
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<unsigned char> attributes(bytes);
        startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        const bool initialized = bytes && InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes);
        HANDLE handles[]{output, sink};
        PROCESS_INFORMATION child{};
        const bool started = initialized &&
            UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                handles, sizeof(handles), nullptr, nullptr) &&
            CreateProcessW(python.c_str(), command.data(), nullptr, nullptr, TRUE,
                CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, worker.parent_path().c_str(),
                &startup.StartupInfo, &child);
        if (initialized) DeleteProcThreadAttributeList(startup.lpAttributeList);
        CloseHandle(sink);
        CloseHandle(output);
        if (!started) {
            Cancel();
            return false;
        }
        process = child.hProcess;
        CloseHandle(child.hThread);
        deadline = GetTickCount64() + (fetchMissing ? 120000 : 20000);
        return true;
    }

    Result Poll(RoarAudio& audio) {
        if (!process || GetTickCount64() > deadline) {
            Cancel();
            return Result::Failed;
        }
        std::array<char, 65536> block;
        for (size_t i = 0; i < 16; ++i) {
            DWORD available = 0;
            if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr) || !available) break;
            DWORD count = 0;
            if (!ReadFile(pipe, block.data(), std::min<DWORD>(available, static_cast<DWORD>(block.size())),
                          &count, nullptr) || wav.size() + count > 128u * 1024 * 1024) {
                Cancel();
                return Result::Failed;
            }
            wav.append(block.data(), count);
        }
        if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT) return Result::Pending;
        DWORD remaining = 0;
        if (PeekNamedPipe(pipe, nullptr, 0, nullptr, &remaining, nullptr) && remaining) return Result::Pending;
        DWORD code = 1;
        GetExitCodeProcess(process, &code);
        std::istringstream stream(std::move(wav), std::ios::in | std::ios::binary);
        Cancel();
        return code == 0 && audio.Open(stream) ? Result::Ready : Result::Failed;
    }
};
}
