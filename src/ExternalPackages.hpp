#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>

namespace GakuStage {
class ExternalPackages {
    std::filesystem::path directory, previousDirectory, legacyDirectory;
    GakuFileDialogService dialog{};
    uint64_t ticket = 0;
    std::string selection;
    mutable std::mutex selectionMutex;

    static std::string Utf8(const std::filesystem::path& name) {
        const auto s = name.u8string();
        return {s.begin(), s.end()};
    }

    static bool Supported(const std::filesystem::path& path) {
        const auto ext = path.extension().wstring();
        if (_wcsicmp(ext.c_str(), L".bundle") && _wcsicmp(ext.c_str(), L".unity3d")) return false;
        const auto filename = path.filename().wstring();
        if (!_wcsicmp(filename.c_str(), L"meni-shuki-rush-scene.bundle") ||
            !_wcsicmp(filename.c_str(), L"meni-shuki-rush.bundle")) return false;
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        std::error_code error;
        if (std::filesystem::symlink_status(path, error).type() != std::filesystem::file_type::regular) return false;
        char header[8]{};
        std::ifstream stream(path, std::ios::binary);
        return stream.read(header, sizeof(header)) && std::memcmp(header, "UnityFS", sizeof(header)) == 0;
    }

public:
    static std::string JsonString(std::string_view value) {
        std::string json = "\"";
        for (unsigned char ch : value) {
            if (ch == '\\' || ch == '"') json += '\\';
            if (ch < 0x20) {
                constexpr char hex[] = "0123456789abcdef";
                json += "\\u00";
                json += hex[ch >> 4];
                json += hex[ch & 15];
            } else json += static_cast<char>(ch);
        }
        return json + '"';
    }

    void Init(const std::wstring& plugins, const GakuHostApi& host) {
        directory = std::filesystem::path(plugins) / L"GakuStage/ExternalStage";
        previousDirectory = std::filesystem::path(plugins) / L"GakuStage.ExternalStage";
        legacyDirectory = std::filesystem::path(plugins) / L"GakuMotion.ExternalStage";
        if (host.queryService) host.queryService(host.hostContext, GAKU_SERVICE_FILE_DIALOG,
            GAKU_SERVICE_VERSION, sizeof(dialog), &dialog);
    }

    std::string Snapshot() const {
        std::set<std::string> files;
        for (const auto& root : {directory, previousDirectory, legacyDirectory}) {
            std::error_code error;
            for (std::filesystem::directory_iterator it(root, error), end; !error && it != end; it.increment(error)) {
                if (Supported(it->path())) files.insert(Utf8(it->path().filename()));
            }
        }
        std::string response;
        {
            std::lock_guard lock(selectionMutex);
            response = "{\"selection\":" + JsonString(selection) + ",\"packages\":[";
        }
        bool first = true;
        for (const auto& file : files) {
            if (!first) response += ',';
            first = false;
            response += JsonString(file);
        }
        return response + "]}";
    }

    std::string Resolve(std::string_view name) const {
        if (name.empty() || name.size() > 4 * 255 || name.find_first_of(R"(\/:<>*?"|)") != name.npos ||
            std::any_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32; })) return {};
        wchar_t filename[256]{};
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), static_cast<int>(name.size()),
                filename, static_cast<int>(std::size(filename) - 1))) return {};
        for (const auto& root : {directory, previousDirectory, legacyDirectory}) {
            const auto path = root / filename;
            if (Supported(path)) return Utf8(path);
        }
        return {};
    }

    bool Select(const std::string& name) {
        if (!name.empty() && Resolve(name).empty()) return false;
        std::lock_guard lock(selectionMutex);
        selection = name;
        return true;
    }

    bool OpenFolder() const {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        return !error && reinterpret_cast<INT_PTR>(
            ShellExecuteW(nullptr, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
    }

    bool BeginImport() {
        if (ticket || !dialog.beginOpen || !dialog.poll || !dialog.release) return false;
        const GakuFileFilter filter{L"Unity 舞台包", L"*.bundle;*.unity3d"};
        const GakuFileDialogRequest request{GAKU_SERVICE_VERSION, sizeof(request), L"导入摄影舞台包", 1, &filter};
        return dialog.beginOpen(dialog.context, &request, &ticket) == GAKU_OK && ticket != 0;
    }

    void CloseDialog() {
        if (ticket && dialog.release) dialog.release(dialog.context, ticket);
        ticket = 0;
    }

    std::string PollImport() {
        if (!ticket) return "{\"state\":\"cancelled\"}";
        GakuFileDialogResult info{};
        auto status = dialog.poll(dialog.context, ticket, sizeof(info), &info, 0, nullptr);
        if (status == GAKU_OK && info.state == GAKU_FILE_DIALOG_PENDING) return "{\"state\":\"pending\"}";
        std::string selected;
        if (status == GAKU_OK && info.state == GAKU_FILE_DIALOG_ACCEPTED && info.requiredBytes > 1 &&
            info.requiredBytes <= 131072) {
            selected.resize(info.requiredBytes);
            status = dialog.poll(dialog.context, ticket, sizeof(info), &info,
                static_cast<uint32_t>(selected.size()), selected.data());
            if (status == GAKU_OK) selected.resize(std::strlen(selected.c_str()));
            else selected.clear();
        }
        CloseDialog();
        if (status == GAKU_OK && info.state == GAKU_FILE_DIALOG_CANCELLED) return "{\"state\":\"cancelled\"}";
        const auto source = std::filesystem::path(std::u8string(selected.begin(), selected.end()));
        if (!_wcsicmp(source.filename().c_str(), L"meni-shuki-rush.bundle"))
            return "{\"state\":\"failed\",\"message\":\"这是旧版 Meni 预制体包，请使用列表中的 Meni 舞台。\"}";
        if (!_wcsicmp(source.filename().c_str(), L"meni-shuki-rush-scene.bundle"))
            return "{\"state\":\"failed\",\"message\":\"Meni 场景已在外部舞台列表中。\"}";
        if (!Supported(source)) return "{\"state\":\"failed\",\"message\":\"请选择有效的 UnityFS 舞台包。\"}";
        const auto destination = directory / source.filename();
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (error) return "{\"state\":\"failed\",\"message\":\"无法创建舞台包目录。\"}";
        wchar_t temp[MAX_PATH]{};
        if (!GetTempFileNameW(directory.c_str(), L"gks", 0, temp)) {
            return "{\"state\":\"failed\",\"message\":\"无法创建舞台导入文件。\"}";
        }
        if (!CopyFileW(source.c_str(), temp, FALSE) || !MoveFileW(temp, destination.c_str())) {
            const DWORD failure = GetLastError();
            DeleteFileW(temp);
            return failure == ERROR_ALREADY_EXISTS || failure == ERROR_FILE_EXISTS
                ? "{\"state\":\"failed\",\"message\":\"同名舞台包已存在，可从列表选择。\"}"
                : "{\"state\":\"failed\",\"message\":\"无法复制舞台包。\"}";
        }
        {
            std::lock_guard lock(selectionMutex);
            selection = Utf8(destination.filename());
        }
        return "{\"state\":\"accepted\"}";
    }
};
}
