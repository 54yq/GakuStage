#pragma once

#include "ExternalPackages.hpp"
#include "NativeAudioDownload.hpp"
#include "NativeOctoDownload.hpp"
#include "UnityStageRuntime.hpp"
#include "NativeVocalSources.hpp"
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>
#include <set>

namespace GakuStage {

class StageOctoCacheRepair {
    using Entry = LiveBundleMountRunner::CacheEntry;
    using MissingEntries = LiveBundleMountRunner::MissingEntries;

    struct Report {
        bool working = false, repairing = false, repairRequested = false;
        size_t checked = 0, total = 0, repaired = 0;
        std::string error;
        std::string activity, current, packageVersion, timelineVersion, scope;
        uintmax_t currentSize = 0, missingBytes = 0;
        std::string confirmation;
        std::shared_ptr<std::atomic_uint> received;
        std::vector<std::string> missing, failed;
    };

    struct PendingCommit {
        Entry item;
        std::filesystem::path source, destination;
    };

    std::mutex mutex;
    std::shared_ptr<const StageTimelineMemory> prepared;
    ULONGLONG preparedUntil{};
    std::condition_variable commitFinished;
    std::optional<PendingCommit> pendingCommit;
    bool commitSucceeded = false;
    // Start and poll the native downloader on the game thread.
    struct TimelineFetch {
        std::string name;
        std::filesystem::path cache;
        bool download;
        NativeOctoDownload::Ticket ticket;
    };
    std::optional<TimelineFetch> pendingTimeline;
    std::string nativeRelative;

#ifdef GAKUSTAGE_TEST_NATIVE_CACHE
public:
    // Test driver supplies captured Octo replies, never a network or game process.
    std::map<std::string,std::string> testOcto;
private:
#endif
    std::string NativeTimeline(const Entry& item, const std::filesystem::path& cache, bool download) {
#ifdef GAKUSTAGE_TEST_NATIVE_CACHE
        return testOcto.contains(item.name) ? testOcto.at(item.name) : std::string{};
#endif
        std::unique_lock lock(mutex);
        if (stopping) return {};
        nativeRelative.clear();
        if (pendingTimeline) return {};
        pendingTimeline.emplace(TimelineFetch{item.name, cache, download, {}});
        report.current = item.name;
        report.currentSize = item.size;
        report.received = std::make_shared<std::atomic_uint>(0);
        report.activity = download ? "downloading" : "checking";
        const bool done = commitFinished.wait_for(lock, std::chrono::seconds(download ? 135 : 8),
            [this]{return stopping || !pendingTimeline;});
        if (!done || stopping) {
            if (pendingTimeline) pendingTimeline->name.clear();
            return {};
        }
        return nativeRelative;
    }

    static std::string ResolveTimeline(UnityIl2CppBridge& il, void* octo, void* storage,
                                       void* storageClass, const TimelineFetch& request) {
        auto objectClass = reinterpret_cast<void*(*)(void*)>(
            GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_object_get_class"));
        auto* loader = il.Invoke(il.classGetMethod(octo, "get_AssetBundleLoader", 0), nullptr);
        if (!objectClass || !loader) return {};
        auto* cls = objectClass(loader);
        void* args[]{il.stringNew(request.name.substr(0,request.name.size()-7).c_str())};
        auto* item = il.Invoke(il.classGetMethod(cls,"GetItemByName",1),loader,args);
        if (!item) return {};
        void* entry[]{item};
        auto* bucket = il.Invoke(il.classGetMethod(cls,"GetStorageBucket",1),loader,entry);
        auto* file = il.Invoke(il.classGetMethod(cls,"GetStorageFileName",1),loader,entry);
        if (!bucket || !file) return {};
        void* location[]{bucket,file};
        const std::filesystem::path path(LiveBundleMountRunner::ReadString(
            il.Invoke(il.classGetMethod(storageClass,"GetStorageFilePath",2),storage,location)));
        if (path.empty()) return {};
        const auto normalized = path.lexically_normal();
        const auto parent = normalized.parent_path().parent_path().parent_path();
        if (CompareStringOrdinal(parent.c_str(), -1, request.cache.lexically_normal().c_str(), -1, TRUE) != CSTR_EQUAL)
            return {};
        const auto rel = normalized.lexically_relative(parent).generic_string();
        return CachePath(rel) ? rel : std::string{};
    }

    static bool ValidateChangedTimeline(const std::filesystem::path& root, const Entry& item,
                                        const std::string& relative) {
        // A current Octo file alone is not evidence that all Stage variants can use it.
        if (!CachePath(relative) || !item.name.ends_with(".bundle") ||
            item.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") !=
                std::string::npos) return false;
        const auto exe = root / L"python.exe";
        std::wstring cmd = L"\"" + exe.wstring() + L"\" -I -B -X utf8 stage_prepare_worker.py --verify-native " +
            std::wstring(item.name.begin(),item.name.end()) + L" " + std::wstring(relative.begin(),relative.end());
        return RunWorker(root, exe, cmd);
    }

    static bool RunWorker(const std::filesystem::path& root, const std::filesystem::path& exe, std::wstring cmd) {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW |
                            BELOW_NORMAL_PRIORITY_CLASS,nullptr,root.c_str(),&si,&child)) return false;
        CloseHandle(child.hThread);
        DWORD code = 1;
        if (WaitForSingleObject(child.hProcess,120000) == WAIT_OBJECT_0)
            GetExitCodeProcess(child.hProcess,&code);
        CloseHandle(child.hProcess);
        return code == 0;
    }
    Report report;
    uint64_t checkSerial = 0;
    std::map<std::string, std::pair<uintmax_t,std::string>> checkedFiles;
    std::string activeRequest;
    bool activeMountRepair = false;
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

    static void AddEntry(std::map<std::string, Entry>& entries, const Entry& item) {
        if (!CachePath(item.relative) || !Hex(item.sha256, 64) || !item.size ||
            !item.name.ends_with(".bundle") || item.name.find_first_of("\\/:") != std::string::npos)
            throw std::runtime_error("舞台依赖清单中包含无效的缓存条目。");
        const auto [previous, added] = entries.try_emplace(item.relative, item);
        if (!added && (previous->second.sha256 != item.sha256 || previous->second.size != item.size ||
                       previous->second.masked != item.masked))
            throw std::runtime_error("同一游戏缓存文件的校验信息不一致。");
    }

    void RepairSelected(const std::filesystem::path& assets, const std::filesystem::path& plugins,
                        const MissingEntries& selected, bool repair) {
        if (selected.empty()) throw std::runtime_error("当前舞台没有待修复的依赖。");
        std::map<std::string, Entry> entries;
        for (const auto& [name, item] : selected) AddEntry(entries, item);
        Ensure(assets, plugins, repair, entries, {});
    }

    // A selector is either a scene bundle or the resolved performance timeline.
    static void Corrections(const std::filesystem::path& assets, const std::string& request,
                            const std::string& timeline, std::map<std::string, Entry>& inputs,
                            std::map<std::string, Entry>& outputs) {
        const auto root = assets.parent_path() / L"Prepare";
        if (!std::filesystem::exists(root / L"corrections.tsv") &&
            !std::filesystem::exists(root / L"corrections.zip")) return; // Legacy installation.
        std::ifstream stream(root / L"corrections.tsv");
        if (!stream || !std::filesystem::is_regular_file(root / L"corrections.zip"))
            throw std::runtime_error("本地修正索引与差分包不配套。");
        for (std::string line; std::getline(stream,line);) {
            std::istringstream fields(line);
            std::string selector, extra;
            Entry result{}, source{};
            if (!(fields >> selector >> result.name >> result.size >> result.sha256 >>
                  source.name >> source.relative >> source.size >> source.sha256 >> source.masked) ||
                fields >> extra || !selector.ends_with(".bundle") || !result.name.ends_with(".bundle") ||
                result.name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-.") != std::string::npos ||
                !result.size || !Hex(result.sha256,64))
                throw std::runtime_error("本地修正索引无效。");
            if (NativeTimelineSource::Replaced(result.name)) continue;
            const auto scene = selector.substr(0,selector.size()-7);
            // Exam variants have independent selectors, even on the same environment.
            const bool inherit = request.find("-exam-") == std::string::npos && request.starts_with(scene+"-");
            if (!request.empty() && selector != timeline && request != scene && !inherit)
                continue;
            if (outputs.try_emplace(result.name,result).second && std::filesystem::exists(assets/result.name) &&
                !LiveBundleMountRunner::VerifyOctoFile(assets/result.name,result.size,result.sha256,false))
                throw std::runtime_error("已有同名文件与修正版本不同，已保留原件：" + result.name);
            if (!std::filesystem::exists(assets/result.name)) AddEntry(inputs,source);
        }
        if (stream.bad()) throw std::runtime_error("读取本地修正索引失败。");
    }

    static void Generate(const std::filesystem::path& assets, const std::map<std::string, Entry>& outputs) {
        const auto root = assets.parent_path() / L"Prepare";
        const auto exe = root / L"python.exe";
        std::wstring cmd = L"\"" + exe.wstring() + L"\" -I -B -X utf8 stage_corrections.py";
        bool needed = false;
        for (const auto& [name,item] : outputs) {
            if (std::filesystem::exists(assets/name)) continue;
            needed = true;
            cmd += L" " + std::wstring(name.begin(),name.end());
        }
        if (!needed) return;
        if (!RunWorker(root,exe,cmd))
            throw std::runtime_error("本地修正生成失败，请检查原生资源缓存及差分包。");
        for (const auto& [name,item] : outputs)
            if (!LiveBundleMountRunner::VerifyOctoFile(assets/name,item.size,item.sha256,false))
                throw std::runtime_error("本地修正校验失败：" + name);
    }

    void Run(const std::filesystem::path& assets, const std::filesystem::path& plugins, bool repair) {
        std::map<std::string, Entry> entries;
        std::vector<std::filesystem::path> files;
        std::map<std::string,std::string> timelineSources;
        std::set<std::string> dependencies, indexed;
        if (!stageResources.Names(assets,files)) throw std::runtime_error("无法读取舞台资源库索引。");
        const bool packed = !files.empty();
        if (packed) {
            std::lock_guard lock(mutex);
            report.current = "StageResources.gsr";
        }
        for (const auto& file : std::filesystem::directory_iterator(assets))
            if (file.is_regular_file()) files.push_back(file.path());
        std::sort(files.begin(),files.end());
        files.erase(std::unique(files.begin(),files.end()),files.end());
        for (const auto& file : files) {
            if (stopping) return;
            const auto key=file.filename().u8string();
            const std::string name(key.begin(),key.end());
            const bool isIndex=name.ends_with(".bundle.octo.tsv");
            const bool isDeps=name.ends_with(".bundle.deps");
            std::string text;
            const bool archived=packed && stageResources.Has(file);
            if (archived && !stageResources.Read(file,text,true))
                throw std::runtime_error("资源库条目校验失败，请恢复安装包：" + name);
            if (!isIndex && !isDeps) continue;
            if ((!archived || std::filesystem::is_regular_file(file)) && !stageResources.Read(file,text))
                throw std::runtime_error("无法读取舞台依赖清单：" + name);
            if (isDeps) {
                std::istringstream list(std::move(text));
                for (std::string dep; list >> dep;) {
                    if (!dep.ends_with(".bundle") || dep.find_first_of("/\\:")!=std::string::npos)
                        throw std::runtime_error("无效的舞台依赖：" + name);
                    dependencies.insert(dep);
                }
                if (name.ends_with("-venue-effects.bundle.deps")) dependencies.insert(name.substr(0,name.size()-5));
                continue;
            }
            std::istringstream input(std::move(text));
            for (std::string line; std::getline(input, line);) {
                if (line.starts_with("\xef\xbb\xbf")) line.erase(0, 3);
                std::istringstream fields(line);
                Entry item;
                std::string extra;
                if (!(fields >> item.name >> item.relative >> item.size >> item.sha256) || fields >> extra)
                    throw std::runtime_error("舞台依赖清单格式有误。");
                if (item.relative.starts_with("local:")) continue;
                indexed.insert(item.name);
                item.masked = item.relative.starts_with("masked:");
                if (item.masked) item.relative.erase(0, 7);
                AddEntry(entries, item);
            }
            if (input.bad()) throw std::runtime_error("读取舞台依赖清单中断。");
        }
        if (entries.empty()) throw std::runtime_error("没有可检查的内置舞台原生资源清单。");

        const auto prepare=plugins/L"GakuStage/Prepare";
        std::map<std::string, Entry> outputs;
        Corrections(assets, {}, {}, entries, outputs);
        if (packed) {
            for (const auto& dep : dependencies) {
                if (NativeTimelineSource::Replaced(dep) || indexed.contains(dep) || outputs.contains(dep)) continue;
                std::ifstream local(assets/dep,std::ios::binary);
                char header[7]{};
                if (!local.read(header,7) || std::memcmp(header,"UnityFS",7))
                    throw std::runtime_error("插件专用资源缺失或损坏，请恢复安装包：" + dep);
            }
        }
        if (packed || std::filesystem::is_regular_file(prepare/L"requests.tsv")) {
            std::ifstream versions(prepare/L"versions.tsv");
            std::string tag,hash,history;
            uint64_t size{};
            std::set<std::string> targets;
            if (packed || versions) {
                if (!(versions>>tag>>hash>>size>>history) || tag!="#stage-v1" ||
                    !StageResources::VerifyArchive(prepare/L"timelines.zip",size,hash))
                    throw std::runtime_error("时间轴补丁包校验失败，请恢复安装包。");
                while (versions>>tag>>hash>>size>>history) targets.insert(tag);
                if (targets.empty()) throw std::runtime_error("时间轴版本索引为空。");
            }
            std::ifstream requests(prepare/L"requests.tsv");
            for (std::string line; std::getline(requests,line);) {
                if (line.empty()) continue;
                std::istringstream fields(line);
                Entry item;
                std::string key,target,object,extra;
                if (!(fields>>key>>target>>item.name>>item.relative>>item.size>>item.sha256>>object) ||
                    fields>>extra || (!NativeTimelineSource::Ordinary(target) && !targets.empty() && !targets.contains(target)) ||
                    object.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)
                    throw std::runtime_error("时间轴资源索引不完整或与版本不匹配。");
                item.masked=item.relative.starts_with("masked:");
                if (item.masked) item.relative.erase(0,7);
                AddEntry(entries,item);
                auto [it,added]=timelineSources.emplace(item.relative,object);
                if (!added && it->second!=object) throw std::runtime_error("时间轴下载索引冲突。");
            }
            if (timelineSources.empty() || requests.bad()) throw std::runtime_error("缺少时间轴资源索引。");
        }
        Ensure(assets, plugins, repair, entries, {}, true, timelineSources);
        if (repair && !stopping && report.failed.empty()) Generate(assets,outputs);
    }

    void Ensure(const std::filesystem::path& assets, const std::filesystem::path& plugins, bool repair,
                const std::map<std::string, Entry>& entries, const std::string& timelineObject, bool wholeLibrary = false,
                const std::map<std::string,std::string>& timelineSources = {}, std::string* alternate = nullptr) {
        const auto cache = plugins.parent_path().parent_path() / L"octo" / L"v1" / L"400";
        LiveBundleMountRunner::OctoCacheLookup lookup(cache, {}, &lookupProgress);
        std::vector<Entry> missing;
        const auto resolve = [&](const Entry& item, bool download) {
            const auto relative = NativeTimeline(item, cache, download);
            if (relative.empty()) return false;
            if (relative == item.relative)
                return LiveBundleMountRunner::VerifyOctoFile(cache / relative, item.size, item.sha256, item.masked);
            std::error_code ec;
            if (!std::filesystem::is_regular_file(cache / relative,ec) || ec) return false;
            if (wholeLibrary && item.name.starts_with("tln_live_"))
                return LiveBundleMountRunner::VerifyOctoFile(cache/relative,
                    std::filesystem::file_size(cache/relative), (cache/relative).filename().string(),false,true);
            if (wholeLibrary && !ValidateChangedTimeline(assets.parent_path()/L"Prepare",item,relative))
                return false;
            if (alternate) *alternate = relative;
            return true;
        };
        const auto presentOnDisk = [&](const Entry& item) {
            const bool timeline=!timelineObject.empty() || timelineSources.contains(item.relative);
            // The timeline worker accepts only canonical and flat Octo paths.
            return !lookup.Find(item.relative,item.size,item.sha256,item.masked,!timeline,wholeLibrary && !timeline).empty();
        };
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
            bool present = presentOnDisk(item);
            if (!present && (!timelineObject.empty() || timelineSources.contains(item.relative)))
                present = resolve(item, false);
            if (!present) missing.push_back(item);
            std::lock_guard lock(mutex);
            ++report.checked;
            if (!present) {
                report.missing.push_back(item.name);
                report.missingBytes += item.size;
            }
        }
        if (wholeLibrary && !stopping) {
            // Approve the exact set of cache entries, never a larger rescan.
            if (!repair) {
                checkedFiles.clear();
                for (const auto& item : missing)
                    checkedFiles.emplace(item.relative, std::make_pair(item.size,item.sha256));
                std::lock_guard lock(mutex);
                if (!missing.empty()) report.confirmation = std::to_string(++checkSerial);
            } else {
                for (const auto& item : missing) {
                    auto it = checkedFiles.find(item.relative);
                    if (it == checkedFiles.end() || it->second.first != item.size || it->second.second != item.sha256)
                        throw std::runtime_error("待下载资源已变化，请重新检查并确认。");
                }
            }
        }
        if (!repair || missing.empty() || stopping) return;

        std::ifstream objects(assets.parent_path() / L"StageOctoObjects.tsv");
        if (!objects && timelineObject.empty()) throw std::runtime_error("未安装游戏资源下载索引。");
        std::map<std::string, std::string> index;
        if (!timelineObject.empty())
            index.emplace(std::filesystem::path(entries.begin()->first).filename().string(), timelineObject);
        else for (std::string digest, object; objects >> digest >> object;) index.emplace(digest, object);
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
            bool repaired = presentOnDisk(item);
            if (!repaired && (!timelineObject.empty() || timelineSources.contains(item.relative))) {
                repaired = resolve(item, true);
            } else if (!repaired) {
                const auto key = std::filesystem::path(item.relative).filename().string();
                if (auto source=timelineSources.find(item.relative); source!=timelineSources.end())
                    index.insert_or_assign(key,source->second);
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

    // The authoritative Octo entry wins even when an older cache object still
    // matches requests.tsv. Only the verified original is passed to Unity.
    NativeTimelineSource::Asset OriginalAsset(const Entry& entry, const std::filesystem::path& cache,
                                               bool scene) {
        if (!entry.name.ends_with(".bundle") || entry.name.size() <= 7 ||
            entry.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") !=
                std::string::npos) throw std::runtime_error("无效的原生资源名。");
        auto relative = NativeTimeline(entry, cache, false);
        if (relative.empty() && !entry.relative.empty() && CachePath(entry.relative) &&
            LiveBundleMountRunner::VerifyOctoFile(cache/entry.relative,entry.size,entry.sha256,false))
            relative = entry.relative;
        auto locate = [&]() -> std::optional<NativeTimelineSource::Asset> {
            if (!CachePath(relative)) return {};
            const auto file = cache / relative;
            std::error_code ec;
            const auto bytes = std::filesystem::file_size(file,ec);
            if (ec || bytes < 256 || bytes > INT32_MAX) return {};
            char head[7]{};
            std::ifstream stream(file,std::ios::binary);
            if (!stream.read(head,7)) return {};
            const bool masked = std::memcmp(head,"UnityFS",7)!=0;
            if (scene && masked) return {};
            const bool pinned = relative == entry.relative;
            if (pinned && bytes != entry.size) return {};
            const auto hash = pinned ? entry.sha256 : file.filename().string();
            if (!LiveBundleMountRunner::VerifyOctoFile(file,bytes,hash,masked,!pinned)) return {};
            auto utf8 = file.u8string();
            return NativeTimelineSource::Asset{entry.name, std::string(utf8.begin(),utf8.end()),masked};
        };
        if (auto hit = locate()) return *hit;
        if (!stopping) {
            relative = NativeTimeline(entry,cache,true);
            if (auto hit = locate()) return *hit;
        }
        throw std::runtime_error("游戏原生资源未就绪或校验失败：" + entry.name);
    }

    void PrepareOriginal(const std::filesystem::path& assets, const std::filesystem::path& plugins,
                         const std::string& request, const std::string& target, const Entry& entry) {
        const auto cache = plugins.parent_path().parent_path()/L"octo/v1/400";
        auto source = std::make_shared<StageTimelineMemory>();
        const auto path = (assets/target).u8string();
        source->path.assign(path.begin(),path.end());
        source->original.timeline = OriginalAsset(entry,cache,true);
        // Singer overrides are overlays. The list of native motions belongs
        // to the common performance, shared by all switchable singers.
        auto base = request.substr(0,request.find("-vocal-"));
        GakuMotion::jsonlite::Value profile;
        std::string error;
        const auto file = (assets/(base+".performance.json")).u8string();
        if (!stageResources.Json(std::string(file.begin(),file.end()),profile,error) ||
            profile.StringPath("timeline","") != target)
            throw std::runtime_error("原生时间轴与舞台配置不匹配：" + request);
        std::string text;
        if (!stageResources.Read(assets/(target+".deps"),text))
            throw std::runtime_error("缺少原生时间轴依赖清单：" + target);
        std::istringstream deps(text);
        std::set<std::string> names;
        for (std::string dep; deps >> dep;) {
            if (auto prop=NativeTimelineSource::OriginalProp(dep); !prop.empty()) names.insert(prop);
        }
        for (auto& name : NativeVocalSources(profile)) names.insert(name+".bundle");
        // Costume-change editions share one unmodified scene. Resolve an
        // adjustment object using the costume code in the authored prop list.
        const auto scene = entry.name.substr(0,entry.name.size()-7);
        if (target == scene + "-change-stage-performance.bundle") {
            const auto* props = profile.Find("actorProps");
            std::string adjustment;
            if (props && props->IsArray()) for (const auto& row : props->arrayItems) {
                const auto prefab = row.StringPath("prefab","");
                if (prefab.size()<6) continue;
                const auto code=prefab.substr(prefab.size()-6);
                if (code.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=std::string::npos) continue;
                Entry candidate{};
                candidate.name="loa_"+scene.substr(4)+"_change_"+code+"-00.bundle";
                if (!adjustment.empty() && adjustment==candidate.name) continue;
                const auto relative=NativeTimeline(candidate,cache,false);
                if (!CachePath(relative)) continue;
                adjustment=candidate.name;
                std::error_code ec;
                if (std::filesystem::is_regular_file(cache/relative,ec)) break;
            }
            if (adjustment.empty()) throw std::runtime_error("缺少原生换装演出调整资源。");
            names.insert(adjustment);
        }
        for (const auto& name : names) {
            if (stopping) return;
            Entry motion{};
            motion.name=name;
            source->original.extra.push_back(OriginalAsset(motion,cache,false));
        }
        std::lock_guard lock(mutex);
        if (!stopping) {
            report.current = entry.name;
            // The existing status contract uses SHA-256, never the logical key.
            if (source->original.timeline.path.ends_with(entry.relative.substr(entry.relative.rfind('/')+1)))
                report.timelineVersion = entry.sha256;
            prepared = std::move(source);
            preparedUntil = GetTickCount64()+120000;
        }
    }

    void Prepare(const std::filesystem::path& assets, const std::filesystem::path& plugins,
                 const std::string& request) {
        const auto root = plugins / L"GakuStage" / L"Prepare";
        if (assets != root.parent_path() / L"Assets" || !std::filesystem::exists(root)) return;
        std::ifstream input(root / L"requests.tsv");
        if (!input) throw std::runtime_error("缺少舞台时间轴索引，请重新安装资源包。");
        std::string key, target, object;
        Entry item;
        // Route built-in Live before the legacy correction/patch machinery.
        // HIF, examination and venue-only requests retain their own preparation.
        {
            std::ifstream live(root / L"requests.tsv");
            for (std::string line; std::getline(live,line);) {
                std::istringstream fields(line);
                std::string id, logical, objectId, extra;
                Entry source{};
                if (!(fields >> id >> logical) || id != request) continue;
                if (!NativeTimelineSource::Ordinary(logical)) break;
                if (!(fields >> source.name >> source.relative >> source.size >> source.sha256 >> objectId)
                    || fields >> extra || !CachePath(source.relative) || !Hex(source.sha256,64)
                    || !source.name.starts_with("tln_live_"))
                    throw std::runtime_error("无效的普通 Live 原生时间轴索引。");
                { std::lock_guard lock(mutex); prepared.reset(); }
                return PrepareOriginal(assets,plugins,request,logical,source);
            }
        }
        if (std::filesystem::exists(root / L"corrections.tsv") || std::filesystem::exists(root / L"corrections.zip")) {
            std::ifstream lookup(root / L"requests.tsv");
            std::string timeline;
            for (std::string line; std::getline(lookup,line);) {
                std::istringstream row(line);
                if (row >> key && key == request) { row >> timeline; break; }
            }
            std::map<std::string, Entry> sources, outputs;
            Corrections(assets,request,timeline,sources,outputs);
            if (!sources.empty()) {
                Ensure(assets,plugins,true,sources,{});
                if (stopping) return;
                if (!report.failed.empty()) throw std::runtime_error("本地修正所需的游戏缓存未补齐。");
                Generate(assets,outputs);
            }
        }
        while (input >> key >> target >> item.name >> item.relative >> item.size >> item.sha256 >> object) {
            if (key != request) continue;
            if (!target.ends_with(".bundle") ||
                target.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-.") != std::string::npos ||
                object.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
                throw std::runtime_error("舞台时间轴索引无效。");
            const auto file = assets / target;
            // Only inspect the selected output. Vocal variants share one receipt.
            std::string version;
            uint64_t bytes{};
            const auto index = root / L"versions.tsv";
            if (std::filesystem::exists(index)) {
                std::ifstream versions(index);
                std::string row, sha, history;
                uint64_t size{};
                std::string package;
                std::error_code ec;
                if (!(versions >> row >> package >> size >> history) || row != "#stage-v1" ||
                    !Hex(package, 64) || std::filesystem::file_size(root / L"timelines.zip", ec) != size || ec)
                    throw std::runtime_error("时间轴差异包与索引不配套，请重新安装资源包。");
                while (versions >> row >> sha >> size >> history) {
                    if (row != target) continue;
                    version = sha;
                    bytes = size;
                    break;
                }
                if (!Hex(version, 64) || !bytes)
                    throw std::runtime_error("时间轴版本索引不完整，请重新安装配套资源包。");
                std::lock_guard lock(mutex);
                report.packageVersion = package;
                report.timelineVersion = version;
            }
            const auto current = [&]() {
                WIN32_FILE_ATTRIBUTE_DATA info{};
                if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &info) ||
                    (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
                const uint64_t size = (uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
                const uint64_t ticks = (uint64_t(info.ftLastWriteTime.dwHighDateTime) << 32) |
                    info.ftLastWriteTime.dwLowDateTime;
                if (size != bytes) return false;
                std::ifstream stamp(root / L"Generated" / (target + ".stamp"));
                std::string sha;
                uint64_t savedBytes{}, savedTime{};
                return (stamp >> sha >> savedBytes >> savedTime) && sha == version &&
                    savedBytes == size && savedTime == ticks;
            };
            std::shared_ptr<StageTimelineMemory> memory;
            std::string alternate;
            const auto runWorker = [&](bool probe) {
                const auto exe = root / L"python.exe";
                std::wstring cmd = L"\"" + exe.wstring() + L"\" -I -B -X utf8 stage_prepare_worker.py " +
                    std::wstring(target.begin(), target.end());
                if (!version.empty()) cmd += L" " + std::wstring(version.begin(), version.end());
                if (probe) cmd += L" --probe";
                else if (memory) cmd += L" --memory-v1 " + memory->tag;
                if (!probe && !alternate.empty())
                    cmd += L" --native-v2 " + std::wstring(alternate.begin(), alternate.end());
                STARTUPINFOW si{};
                si.cb = sizeof(si);
                PROCESS_INFORMATION child{};
                if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW |
                                    BELOW_NORMAL_PRIORITY_CLASS, nullptr, root.c_str(), &si, &child))
                    throw std::runtime_error("无法启动舞台时间轴还原工具。");
                CloseHandle(child.hThread);
                DWORD code = 1;
                const auto wait = WaitForSingleObject(child.hProcess, 120000);
                if (wait == WAIT_OBJECT_0) GetExitCodeProcess(child.hProcess, &code);
                CloseHandle(child.hProcess);
                if (code == 11)
                    throw std::runtime_error("本地时间轴与已知版本不符，已保留原文件。请先备份并移出 Assets 再重试：" + target);
                return code;
            };
            const auto utf8File = file.u8string();
            // Ending imports may have left a development copy beside the live index.
            const bool localTimeline = request.find("-ending-") == std::string::npos &&
                std::filesystem::is_regular_file(file);
            {
                std::lock_guard lock(mutex);
                if (!localTimeline && prepared && prepared->path == std::string(utf8File.begin(),utf8File.end()) &&
                    prepared->version == version && prepared->size == bytes) return;
                prepared.reset();
            }
            if (localTimeline) {
                if (version.empty() || current()) return; // Legacy distributions have no version index.
                const auto result = runWorker(true);
                if (result == 0 && current()) return;
                if (result != 10)
                    throw std::runtime_error("校验本地时间轴失败，请检查版本索引和资源包。");
            }
            item.masked = item.relative.starts_with("masked:");
            if (item.masked) item.relative.erase(0, 7);
            if (!CachePath(item.relative) || !Hex(item.sha256, 64) || !item.size || item.size > INT32_MAX)
                throw std::runtime_error("时间轴缓存索引无效。");
            Ensure(assets, plugins, true, {{item.relative, item}}, object, false, {}, &alternate);
            {
                std::lock_guard lock(mutex);
                if (stopping || !report.failed.empty()) return;
                report.activity = "timeline";
                report.current = target;
            }
            // Legacy workers ignore unknown arguments. Only request a mapping
            // when the installed worker supports the protocol.
            if (!version.empty()) {
                std::ifstream script(root / L"stage_prepare_worker.py", std::ios::binary);
                const std::string source((std::istreambuf_iterator<char>(script)), {});
                if (source.find("--memory-v1") != std::string::npos) {
                    memory = std::make_shared<StageTimelineMemory>();
                    if (!memory->Create(file,version,bytes))
                        throw std::runtime_error("无法分配舞台时间轴共享内存。");
                }
            }
            const auto code = runWorker(false);
            if (code == 12)
                throw std::runtime_error("当前游戏时间轴无法安全重建，请更新舞台资源包：" + item.name);
            if (memory) {
                if (code || !memory->Verified())
                    throw std::runtime_error("舞台时间轴内存还原或校验失败。");
                std::lock_guard lock(mutex);
                if (!stopping) {
                    prepared = std::move(memory);
                    preparedUntil = GetTickCount64() + 120000;
                }
                return;
            }
            if (code || !std::filesystem::is_regular_file(file) || (!version.empty() && !current()))
                throw std::runtime_error("时间轴还原失败，请检查资源包、游戏缓存和可用磁盘空间。");
            return;
        }
        if (!input.eof()) throw std::runtime_error("无法解析舞台时间轴索引。");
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
    std::shared_ptr<const StageTimelineMemory> Prepared(const std::filesystem::path& file) {
        const auto path = file.u8string();
        std::lock_guard lock(mutex);
        if (prepared && prepared->path == std::string(path.begin(),path.end())) return prepared;
        return {};
    }
    bool Preparing() {
        std::lock_guard lock(mutex);
        return report.working;
    }
    void Consume(const std::shared_ptr<const StageTimelineMemory>& used) {
        std::lock_guard lock(mutex);
        if (prepared == used) prepared.reset();
    }
    ~StageOctoCacheRepair() { Wait(); }

    void Tick(UnityIl2CppBridge& il) {
        std::lock_guard lock(mutex);
        // A completed prepare may be abandoned before mount.
        if (prepared && GetTickCount64() >= preparedUntil) prepared.reset();
        if (pendingTimeline && pendingTimeline->name.empty()) pendingTimeline.reset();
        if ((!pendingCommit && !pendingTimeline) || stopping) return;
        auto* octo = il.FindClass("Octo", "OctoManager");
        if (!octo || !il.ReadBool(il.classGetMethod(octo, "get_IsSetupped", 0), nullptr)) return;
        auto objectClass = reinterpret_cast<void*(*)(void*)>(
            GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"), "il2cpp_object_get_class"));
        auto* manager = il.Invoke(il.classGetMethod(octo, "get_Caching", 0), nullptr);
        if (!objectClass || !manager) return;
        auto* storage = il.Invoke(il.classGetMethod(objectClass(manager), "get_StorageCaching", 0), manager);
        auto* storageClass = storage ? objectClass(storage) : nullptr;
        if (!storageClass || !il.ReadBool(il.classGetMethod(storageClass, "get_IsReady", 0), storage)) return;
        if (pendingTimeline) {
            auto& req = *pendingTimeline;
            bool ok = true;
            if (req.download) {
                if (!req.ticket) req.ticket = NativeOctoDownload::Start(il, {req.name}, true);
                auto done = NativeOctoDownload::Poll(il,req.ticket);
                if (report.received) *report.received = static_cast<unsigned>(
                    NativeOctoDownload::DownloadedBytes(il,req.ticket));
                if (!done.has_value()) return;
                ok = *done;
            }
            if (ok) nativeRelative = ResolveTimeline(il,octo,storage,storageClass,req);
            pendingTimeline.reset();
            commitFinished.notify_one();
            return;
        }
        commitSucceeded = Commit(il, octo, storage, storageClass, *pendingCommit);
        pendingCommit.reset();
        commitFinished.notify_one();
    }

    bool Start(const std::filesystem::path& assets, const std::filesystem::path& plugins, bool repair, std::string request = {},
               const MissingEntries* selected = nullptr, std::string confirmation = {}) {
        std::lock_guard lock(mutex);
        if (selected && (selected->empty() || !request.empty())) return false;
        if (repair && !selected && request.empty() &&
            (report.working || confirmation.empty() || report.confirmation != confirmation ||
             report.scope != "library" || !report.error.empty())) return false;
        if (report.working) return !selected && !activeMountRepair && repair && report.repairRequested && activeRequest == request;
        activeMountRepair = selected != nullptr;
        activeRequest = request;
        if (worker.valid() && worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        stopping = false;
        report = {};
        report.working = true;
        report.scope = selected ? "mount" : request.empty() ? "library" : "timeline";
        report.repairRequested = repair;
        report.activity = "checking";
        lookupProgress.searching = false;
        lookupProgress.scanned = 0;
        try {
            worker = std::async(std::launch::async, [this, assets, plugins, repair, request,
                scope = selected ? *selected : MissingEntries{}, scoped = selected != nullptr] {
                std::string error;
                try {
                    if (scoped) RepairSelected(assets, plugins, scope, repair);
                    else if (request.empty()) Run(assets, plugins, repair);
                    else Prepare(assets, plugins, request);
                }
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
            pendingTimeline.reset();
            prepared.reset();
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
            ",\"missingBytes\":" + std::to_string(report.missingBytes) +
            ",\"confirmation\":" + ExternalPackages::JsonString(report.confirmation) +
            ",\"checked\":" + std::to_string(report.checked) + ",\"total\":" + std::to_string(report.total) +
            ",\"repaired\":" + std::to_string(report.repaired) + ",\"error\":" + ExternalPackages::JsonString(report.error) +
            ",\"scope\":" + ExternalPackages::JsonString(report.scope) +
            ",\"packageVersion\":" + ExternalPackages::JsonString(report.packageVersion) +
            ",\"timelineVersion\":" + ExternalPackages::JsonString(report.timelineVersion) +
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
