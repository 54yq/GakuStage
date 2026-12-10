#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace GakuStage {

class NativeOctoDownload {
public:
    struct Job {
        void* handle = nullptr;
        void* completed = nullptr;
        void* failed = nullptr;
        void* downloadedBytes = nullptr;
        bool assetBundle = false;
        ULONGLONG deadline = 0;
        void (*freeHandle)(void*) = nullptr;
        void* (*getTarget)(void*) = nullptr;
        std::vector<std::string> resources;
        ~Job() { if (handle) freeHandle(handle); }
    };
    using Ticket = std::shared_ptr<Job>;

    template<class Bridge>
    static Ticket Start(Bridge& il, const std::vector<std::string>& candidates, bool assetBundle = false) {
        const auto octo = il.FindClass("Octo", "OctoManager");
        if (!octo || !Bool(il, il.classGetMethod(octo, "get_IsSetupped", 0), nullptr).value_or(false))
            return {};
        const auto exists = il.FindMethodWithParams(octo, assetBundle ? "IsAssetBundleExists" : "IsResourceExists", 1,
                                                    "System.String");
        const auto caching = il.Invoke(il.classGetMethod(octo, "get_Caching", 0), nullptr);
        if (!exists || !caching) return {};

        auto job = std::make_shared<Job>();
        job->assetBundle = assetBundle;
        for (const auto& name : candidates) {
            auto resource = name;
            if (!ResourceCall(il, exists, nullptr, resource)) {
                if (!resource.ends_with(".bundle")) return {};
                resource.resize(resource.size() - 7);
                if (!ResourceCall(il, exists, nullptr, resource)) return {};
            }
            job->resources.push_back(std::move(resource));
        }
        if (Confirm(il, job->resources, job->assetBundle)) return job;

        const auto factory = il.FindClass("Octo", "BulkDownloaderFactory");
        const auto create = il.FindMethodWithParams(factory, assetBundle ? "CreateAssetBundle" : "CreateResource", 1,
                                                    "System.Boolean");
        uint8_t no = 0;
        void* options[]{&no};
        auto* downloader = il.Invoke(create, nullptr, options);
        const auto klass = ObjectClass(downloader);
        if (!klass) return {};
        job->freeHandle = il.gcFree;
        job->getTarget = il.gcTarget;
        job->handle = il.gcNew(downloader, false);
        if (!job->handle) return {};

        const auto add = il.FindMethodWithParams(klass, "Add", 2, "System.String", "System.Boolean");
        const auto skip = il.classGetMethod(klass, "RemoveLatestCached", 0);
        const auto start = il.classGetMethod(klass, "DownloadAll", 0);
        job->completed = il.classGetMethod(klass, "get_IsTaskCompleted", 0);
        job->failed = il.classGetMethod(klass, "get_IsError", 0);
        job->downloadedBytes = il.classGetMethod(klass, "get_DownloadedBytes", 0);
        if (!add || !skip || !start || !job->completed || !job->failed) return {};
        for (const auto& resource : job->resources) {
            if (Confirm(il, {resource}, assetBundle)) continue;
            void* args[]{il.stringNew(resource.c_str()), &no};
            if (!args[0] || !Bool(il, add, downloader, args).value_or(false)) return {};
        }
        if (!il.InvokeSetter(skip, downloader, nullptr) || !il.InvokeSetter(start, downloader, nullptr))
            return {};
        job->deadline = GetTickCount64() + 120000;
        return job;
    }

    // Empty means the game still owns an active download. False is a terminal error.
    template<class Bridge>
    static std::optional<bool> Poll(Bridge& il, const Ticket& job) {
        if (!job) return false;
        if (!job->handle) return Confirm(il, job->resources, job->assetBundle);
        auto* downloader = job->getTarget(job->handle);
        if (!downloader) return false;
        const auto completed = Bool(il, job->completed, downloader);
        if (!completed) return false;
        if (!*completed) {
            if (GetTickCount64() >= job->deadline) return false;
            return std::nullopt;
        }
        const auto failed = Bool(il, job->failed, downloader);
        if (!failed || *failed) return false;
        return Confirm(il, job->resources, job->assetBundle);
    }

    template<class Bridge>
    static uint64_t DownloadedBytes(Bridge& il, const Ticket& job) {
        if (!job || !job->handle || !job->downloadedBytes) return 0;
        auto* downloader = job->getTarget(job->handle);
        if (!downloader) return 0;
        auto* boxed = il.Invoke(job->downloadedBytes, downloader);
        const auto type = ObjectClass(boxed);
        if (!type) return 0;
        auto* value = il.objectUnbox(boxed);
        if (!value) return 0;
        if (type == il.FindClass("System", "UInt64")) return *static_cast<const uint64_t*>(value);
        if (type == il.FindClass("System", "Int64")) return std::max<int64_t>(0, *static_cast<const int64_t*>(value));
        return 0;
    }

private:
    static void* ObjectClass(void* object) {
        using Function = void* (*)(void*);
        const auto fn = reinterpret_cast<Function>(GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"),
                                                                   "il2cpp_object_get_class"));
        return object && fn ? fn(object) : nullptr;
    }

    template<class Bridge>
    static std::optional<bool> Bool(Bridge& il, void* method, void* owner, void** args = nullptr) {
        auto* boxed = il.Invoke(method, owner, args);
        const auto booleanClass = il.FindClass("System", "Boolean");
        if (!boxed || !booleanClass || ObjectClass(boxed) != booleanClass) return std::nullopt;
        const auto value = static_cast<const uint8_t*>(il.objectUnbox(boxed));
        return value ? std::optional<bool>(*value != 0) : std::nullopt;
    }

    template<class Bridge>
    static bool ResourceCall(Bridge& il, void* method, void* owner, const std::string& name) {
        void* args[]{il.stringNew(name.c_str())};
        return args[0] && Bool(il, method, owner, args).value_or(false);
    }

    template<class Bridge>
    static bool Confirm(Bridge& il, const std::vector<std::string>& resources, bool assetBundle) {
        const auto octo = il.FindClass("Octo", "OctoManager");
        if (!octo) return false;
        auto* cache = il.Invoke(il.classGetMethod(octo, "get_Caching", 0), nullptr);
        const auto klass = ObjectClass(cache);
        const auto latest = il.FindMethodWithParams(klass, assetBundle ? "IsLatestAssetBundleCached" : "IsLatestResourceCached",
                                                    1, "System.String");
        const auto used = il.FindMethodWithParams(klass, assetBundle ? "MarkAssetBundleAsUsed" : "MarkResourceAsUsed",
                                                  1, "System.String");
        if (!latest || !used) return false;
        for (const auto& resource : resources) {
            if (!ResourceCall(il, latest, cache, resource) || !ResourceCall(il, used, cache, resource))
                return false;
        }
        return true;
    }
};

}
