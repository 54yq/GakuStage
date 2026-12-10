#pragma once

#include "ExternalPackages.hpp"
#include "NativeAudioDownload.hpp"
#include "UnityStageRuntime.hpp"
#include <limits>
#include <mutex>

namespace GakuStage {

class StageOctoCacheRepair {
    struct Entry {
        std::string name, relative, sha256;
        uintmax_t size = 0;
        bool masked = false;
    };

    struct Report {
        bool working = false, repairing = false;
        size_t checked = 0, total = 0, repaired = 0;
        std::string error;
        std::vector<std::string> missing, failed;
    };

    std::mutex mutex;
    Report report;
    std::atomic_bool stopping = false;
    std::future<void> worker;

    static bool Hex(std::string_view value, size_t width = 0) {
        return !value.empty() && (!width || value.size() == width) &&
            value.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos;
    }

    static bool CachePath(std::string_view relative) {
        const auto split = relative.find('/');
        const auto last = relative.rfind('/');
        return split == 1 && relative.front() >= '0' && relative.front() <= '9' &&
            last > split && Hex(relative.substr(split + 1, last - split - 1)) &&
            Hex(relative.substr(last + 1), 32);
    }

    static bool HaveFile(const std::filesystem::path& cache, const Entry& item) {
        const auto path = cache / item.relative;
        return LiveBundleMountRunner::VerifyOctoFile(path, item.size, item.sha256, item.masked) ||
            LiveBundleMountRunner::VerifyOctoFile(cache / (L"A" + path.filename().wstring()),
                                                 item.size, item.sha256, item.masked);
    }

    void Run(const std::filesystem::path& assets, const std::filesystem::path& plugins, bool repair) {
        std::map<std::string, Entry> entries;
        for (const auto& file : std::filesystem::directory_iterator(assets)) {
            if (stopping) return;
            if (!file.is_regular_file() || !file.path().filename().wstring().ends_with(L".bundle.octo.tsv")) continue;
            std::ifstream input(file.path());
            if (!input) throw std::runtime_error("无法读取舞台依赖清单。");
            for (std::string line; std::getline(input, line);) {
                if (line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
                std::istringstream fields(line);
                Entry item;
                std::string extra;
                if (!(fields >> item.name >> item.relative >> item.size >> item.sha256) || fields >> extra)
                    throw std::runtime_error("舞台依赖清单格式有误。");
                if (item.relative.starts_with("local:")) continue;
                item.masked = item.relative.starts_with("masked:");
                if (item.masked) item.relative.erase(0, 7);
                if (!CachePath(item.relative) || !Hex(item.sha256, 64) || !item.size ||
                    !item.name.ends_with(".bundle") || item.name.find_first_of("\\/:") != std::string::npos)
                    throw std::runtime_error("舞台依赖清单中包含无效的缓存条目。");
                const auto [previous, added] = entries.try_emplace(item.relative, item);
                if (!added && (previous->second.sha256 != item.sha256 || previous->second.size != item.size ||
                               previous->second.masked != item.masked))
                    throw std::runtime_error("同一游戏缓存文件的校验信息不一致。");
            }
            if (input.bad()) throw std::runtime_error("读取舞台依赖清单中断。");
        }
        if (entries.empty()) throw std::runtime_error("没有可检查的内置舞台原生资源清单。");

        const auto cache = plugins.parent_path().parent_path() / L"octo" / L"v1" / L"400";
        std::vector<Entry> missing;
        {
            std::lock_guard lock(mutex);
            report.total = entries.size();
        }
        for (const auto& [relative, item] : entries) {
            if (stopping) return;
            const bool present = HaveFile(cache, item);
            if (!present) missing.push_back(item);
            std::lock_guard lock(mutex);
            ++report.checked;
            if (!present) report.missing.push_back(item.name);
        }
        if (!repair || missing.empty() || stopping) return;

        std::ifstream objects(assets.parent_path() / L"StageOctoObjects.tsv");
        if (!objects) throw std::runtime_error("未安装游戏资源下载索引。");
        std::map<std::string, std::string> index;
        for (std::string digest, object; objects >> digest >> object;) index.emplace(digest, object);
        {
            std::lock_guard lock(mutex);
            report.repairing = true;
        }
        NativeAudioDownload downloader;
        for (const auto& item : missing) {
            if (stopping) return;
            bool repaired = HaveFile(cache, item);
            if (!repaired) {
                const auto key = std::filesystem::path(item.relative).filename().string();
                const auto object = index.find(key);
                if (object != index.end() && item.size <= (std::numeric_limits<int>::max)()) {
                    const auto task = downloader.StartObject(cache, item.relative, object->second,
                        static_cast<int>(item.size), {}, item.sha256);
                    if (task.valid() && task.get()) repaired = HaveFile(cache, item);
                }
            }
            std::lock_guard lock(mutex);
            if (repaired) ++report.repaired;
            else report.failed.push_back(item.name);
        }
    }

    static std::string Names(const std::vector<std::string>& names) {
        std::string result = "[";
        for (const auto& name : names) {
            if (result.size() > 1) result += ',';
            result += ExternalPackages::JsonString(name);
        }
        return result + "]";
    }

public:
    ~StageOctoCacheRepair() { Wait(); }

    bool Start(const std::filesystem::path& assets, const std::filesystem::path& plugins, bool repair) {
        std::lock_guard lock(mutex);
        if (report.working || (worker.valid() && worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
            return false;
        stopping = false;
        report = {};
        report.working = true;
        try {
            worker = std::async(std::launch::async, [this, assets, plugins, repair] {
                std::string error;
                try { Run(assets, plugins, repair); }
                catch (const std::runtime_error& failure) { error = failure.what(); }
                catch (...) { error = "检查游戏缓存时发生错误。"; }
                std::lock_guard lock(mutex);
                report.error = std::move(error);
                report.working = false;
            });
        } catch (...) {
            report.working = false;
            return false;
        }
        return true;
    }

    void Wait() {
        stopping = true;
        if (worker.valid()) worker.wait();
    }

    std::string Status() {
        std::lock_guard lock(mutex);
        return std::string("{\"working\":") + (report.working ? "true" : "false") +
            ",\"phase\":\"" + (report.repairing ? "repair" : "check") + "\"" +
            ",\"checked\":" + std::to_string(report.checked) + ",\"total\":" + std::to_string(report.total) +
            ",\"repaired\":" + std::to_string(report.repaired) + ",\"error\":" + ExternalPackages::JsonString(report.error) +
            ",\"missing\":" + Names(report.missing) + ",\"failed\":" + Names(report.failed) + "}";
    }
};

}  // namespace GakuStage
