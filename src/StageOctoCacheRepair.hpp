#pragma once

#include "ExternalPackages.hpp"
#include "NativeAudioDownload.hpp"
#include "UnityStageRuntime.hpp"
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>

namespace GakuStage {

class StageOctoCacheRepair {
    struct Entry {
        std::string name, relative, sha256;
        uintmax_t size = 0;
        bool masked = false;
    };

    struct Report {
        bool working = false, repairing = false, repairRequested = false;
        size_t checked = 0, total = 0, repaired = 0;
        std::string error;
        std::string activity, current;
        uintmax_t currentSize = 0;
        std::shared_ptr<std::atomic_uint> received;
        std::vector<std::string> missing, failed;
    };

    struct PendingCommit {
        Entry item;
        std::filesystem::path source, destination;
    };

    std::mutex mutex;
    std::condition_variable commitFinished;
    std::optional<PendingCommit> pendingCommit;
    bool commitSucceeded = false;
    Report report;
    LiveBundleMountRunner::CacheProgress lookupProgress;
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

    static bool Commit(UnityIl2CppBridge& il, void* octo, void* storage, void* storageClass,
                       const PendingCommit& work) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto objectClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_get_class"));
        if (!objectClass || work.item.size > INT32_MAX) return false;
        auto* loader = il.Invoke(il.classGetMethod(octo, "get_AssetBundleLoader", 0), nullptr);
        auto* loaderClass = loader ? objectClass(loader) : nullptr;
        if (!loaderClass) return false;
        const auto name = work.item.name.substr(0, work.item.name.size() - 7);
        void* nameArgs[]{il.stringNew(name.c_str())};
        auto* item = il.Invoke(il.classGetMethod(loaderClass, "GetItemByName", 1), loader, nameArgs);
        auto* itemClass = item ? objectClass(item) : nullptr;
        if (!itemClass || il.ReadValue<int32_t>(il.classGetMethod(itemClass, "get_Size", 0), item, -1) !=
                static_cast<int32_t>(work.item.size)) return false;

        void* itemArgs[]{item};
        auto* bucket = il.Invoke(il.classGetMethod(loaderClass, "GetStorageBucket", 1), loader, itemArgs);
        auto* fileName = il.Invoke(il.classGetMethod(loaderClass, "GetStorageFileName", 1), loader, itemArgs);
        if (!bucket || !fileName) return false;
        void* pathArgs[]{bucket, fileName};
        const auto nativePath = LiveBundleMountRunner::ReadString(
            il.Invoke(il.classGetMethod(storageClass, "GetStorageFilePath", 2), storage, pathArgs));
        const std::filesystem::path resolved(nativePath);
        if (nativePath.empty() || CompareStringOrdinal(resolved.lexically_normal().c_str(), -1,
                work.destination.lexically_normal().c_str(), -1, TRUE) != CSTR_EQUAL) return false;
        if (LiveBundleMountRunner::OctoCacheLookup::HasNativeMetadata(work.destination) &&
            LiveBundleMountRunner::VerifyOctoFile(work.destination, work.item.size, work.item.sha256,
                                                  work.item.masked)) return true;

        auto* base = il.FindClass("Octo.Caching", "OctoBaseCaching");
        auto parentClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_class_get_parent"));
        if (!base || !parentClass) return false;
        auto* ancestor = storageClass;
        while (ancestor && ancestor != base) ancestor = parentClass(ancestor);
        if (ancestor != base) return false;
        auto* reserve = il.FindMethodWithParams(base, "BookOccupied", 1, "Int64");
        auto* commit = il.FindMethodWithParams(base, "DefiniteOccupiedByFilePath", 4, "String", "String");
        if (!reserve || !commit) return false;
        const auto sizeType = il.typeGetName(il.methodGetParam(commit, 3));
        if (!sizeType || std::string_view(sizeType) != "System.Int32") return false;
        const auto source = work.source.u8string();
        const auto target = work.destination.u8string();
        int32_t size = static_cast<int32_t>(work.item.size);
        int64_t reservation = size;
        void* reserveArgs[]{&reservation};
        void* commitArgs[]{bucket, il.stringNew(reinterpret_cast<const char*>(source.c_str())),
            il.stringNew(reinterpret_cast<const char*>(target.c_str())), &size};
        if (!commitArgs[1] || !commitArgs[2] || !il.InvokeSetter(reserve, storage, reserveArgs) ||
            !il.InvokeSetter(commit, storage, commitArgs)) return false;

        // A bucket retained in Octo's in-memory index can suppress its normal
        // metadata write even if that bucket was removed from disk in this session.
        const auto meta = work.destination.parent_path() / L".meta";
        std::error_code ec;
        if (std::filesystem::file_size(meta, ec) == 8 && !ec) return true;
        if (std::filesystem::file_size(work.destination, ec) != work.item.size || ec) return false;
        void* bucketArgs[]{bucket};
        auto* entry = il.Invoke(il.classGetMethod(base, "GetStorage", 1), storage, bucketArgs);
        if (!entry) return false;
        auto* write = il.FindMethodWithParams(objectClass(entry), "WriteMeta", 1, "String");
        const auto metaPath = meta.u8string();
        void* metaArgs[]{il.stringNew(reinterpret_cast<const char*>(metaPath.c_str()))};
        return metaArgs[0] && il.InvokeSetter(write, entry, metaArgs);
    }

    bool WaitForCommit(PendingCommit work) {
        std::unique_lock lock(mutex);
        if (stopping) return false;
        pendingCommit = std::move(work);
        commitSucceeded = false;
        const bool done = commitFinished.wait_for(lock, std::chrono::seconds(30),
            [this] { return stopping || !pendingCommit; });
        pendingCommit.reset();
        return done && !stopping && commitSucceeded;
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
        LiveBundleMountRunner::OctoCacheLookup lookup(cache, {}, &lookupProgress);
        std::vector<Entry> missing;
        {
            std::lock_guard lock(mutex);
            report.total = entries.size();
        }
        for (const auto& [relative, item] : entries) {
            if (stopping) return;
            {
                std::lock_guard lock(mutex);
                report.current = item.name;
            }
            const bool present = !lookup.Find(item.relative, item.size, item.sha256, item.masked, true).empty();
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
        static std::atomic_uint64_t nextBatch = 0;
        const auto staging = plugins / L"GakuStage" / L"OctoStaging" /
            (std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) +
             L"-" + std::to_wstring(++nextBatch));
        for (const auto& item : missing) {
            if (stopping) break;
            bool repaired = !lookup.Find(item.relative, item.size, item.sha256, item.masked, true).empty();
            if (!repaired) {
                const auto key = std::filesystem::path(item.relative).filename().string();
                const auto object = index.find(key);
                if (object != index.end() && item.size <= (std::numeric_limits<int>::max)()) {
                    const auto source = staging / key;
                    const auto target = cache / item.relative;
                    auto received = std::make_shared<std::atomic_uint>(0);
                    {
                        std::lock_guard lock(mutex);
                        report.activity = "downloading";
                        report.current = item.name;
                        report.currentSize = item.size;
                        report.received = received;
                    }
                    const auto task = downloader.StartObject(staging, key, object->second,
                        static_cast<int>(item.size), received, item.sha256);
                    if (task.valid() && task.get() &&
                        LiveBundleMountRunner::VerifyOctoFile(source, item.size, item.sha256, item.masked)) {
                        {
                            std::lock_guard lock(mutex);
                            report.activity = "importing";
                        }
                        if (WaitForCommit({item, source, target})) {
                            for (int attempt = 0; attempt < 10 && !stopping; ++attempt) {
                                if (LiveBundleMountRunner::OctoCacheLookup::HasNativeMetadata(target)) {
                                    repaired = LiveBundleMountRunner::VerifyOctoFile(
                                        target, item.size, item.sha256, item.masked);
                                    break;
                                }
                                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                            }
                        }
                    }
                    std::error_code ec;
                    std::filesystem::remove(source, ec);
                }
            }
            std::lock_guard lock(mutex);
            if (repaired) ++report.repaired;
            else report.failed.push_back(item.name);
        }
        std::error_code ec;
        std::filesystem::remove(staging, ec);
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

    void Tick(UnityIl2CppBridge& il) {
        std::lock_guard lock(mutex);
        if (!pendingCommit || stopping) return;
        auto* octo = il.FindClass("Octo", "OctoManager");
        if (!octo || !il.ReadBool(il.classGetMethod(octo, "get_IsSetupped", 0), nullptr)) return;
        auto objectClass = reinterpret_cast<void*(*)(void*)>(
            GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_object_get_class"));
        auto* manager = il.Invoke(il.classGetMethod(octo, "get_Caching", 0), nullptr);
        if (!objectClass || !manager) return;
        auto* storage = il.Invoke(il.classGetMethod(objectClass(manager), "get_StorageCaching", 0), manager);
        auto* storageClass = storage ? objectClass(storage) : nullptr;
        if (!storageClass || !il.ReadBool(il.classGetMethod(storageClass, "get_IsReady", 0), storage)) return;
        commitSucceeded = Commit(il, octo, storage, storageClass, *pendingCommit);
        pendingCommit.reset();
        commitFinished.notify_one();
    }

    bool Start(const std::filesystem::path& assets, const std::filesystem::path& plugins, bool repair) {
        std::lock_guard lock(mutex);
        if (report.working) return repair && report.repairRequested;
        if (worker.valid() && worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        stopping = false;
        report = {};
        report.working = true;
        report.repairRequested = repair;
        report.activity = "checking";
        lookupProgress.searching = false;
        lookupProgress.scanned = 0;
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
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        commitFinished.notify_one();
        if (worker.valid()) worker.wait();
    }

    int MountProgress() {
        std::lock_guard lock(mutex);
        // Always re-check the requested stage. A failure elsewhere in the library
        // must not prevent a stage whose own dependencies were repaired from loading.
        if (!report.working) return 100;
        if (report.missing.empty()) return 0;
        return static_cast<int>(std::min<size_t>(99, report.repaired * 100 / report.missing.size()));
    }

    std::string Status() {
        std::lock_guard lock(mutex);
        return std::string("{\"working\":") + (report.working ? "true" : "false") +
            ",\"phase\":\"" + (report.repairing ? "repair" : "check") + "\"" +
            ",\"checked\":" + std::to_string(report.checked) + ",\"total\":" + std::to_string(report.total) +
            ",\"repaired\":" + std::to_string(report.repaired) + ",\"error\":" + ExternalPackages::JsonString(report.error) +
            ",\"activity\":" + ExternalPackages::JsonString(report.activity) +
            ",\"current\":" + ExternalPackages::JsonString(report.current) +
            ",\"currentSize\":" + std::to_string(report.currentSize) +
            ",\"receivedBytes\":" + std::to_string(report.received ? report.received->load() : 0) +
            ",\"searching\":" + (lookupProgress.searching ? "true" : "false") +
            ",\"scanned\":" + std::to_string(lookupProgress.scanned.load()) +
            ",\"missing\":" + Names(report.missing) + ",\"failed\":" + Names(report.failed) + "}";
    }
};

}  // namespace GakuStage
