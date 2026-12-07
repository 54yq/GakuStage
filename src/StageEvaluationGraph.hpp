#pragma once
#if __has_include(<GbbEvaluationTrace.h>)
#include "StageActorParameters.hpp"
#include <GbbEvaluationTrace.h>

namespace GakuStage {
class StageEvaluationGraph {
    UnityIl2CppBridge& il;
    actor_parameter_probe::Reflection reflect;
    void* graphClass{};
    void* handleClass{};
    void* expectedJobType{};
    void* returnType(void* method) const {
        if (!method || !methodReturn || !fromType) return nullptr;
        auto* type = methodReturn(method);
        return type ? fromType(type) : nullptr;
    }
    void* (*methodReturn)(void*){};
    void* (*fromType)(void*){};
    void *getRoot{}, *getOutput{}, *outputHandle{}, *outputSource{}, *getInput{}, *inputCount{}, *getJobType{}, *getJobData{}, *isValid{}, *validHandle{};
    void* animator{};
    const std::array<void*, GBB_EVAL_BONES>& transforms;
    GbbSnapshotEvaluationJobFn snapshot{};
    GbbSnapshotEvaluationCacheFn cacheSnapshot{};
    std::vector<GbbEvaluationCacheSnapshot>* caches{};
    unsigned visited{};
    std::vector<std::string> jobs;
    std::array<GbbSwingIsolationTarget, 2> sharedSwingRoots{};

    struct Pinned {
        UnityIl2CppBridge& il;
        void* pin{};
        Pinned(UnityIl2CppBridge& bridge, void* object) : il(bridge), pin(object ? il.gcNew(object, true) : nullptr) {}
        ~Pinned() { if (pin) il.gcFree(pin); }
        void* Raw() const { return pin ? il.objectUnbox(il.gcTarget(pin)) : nullptr; }
        Pinned(const Pinned&) = delete;
        Pinned& operator=(const Pinned&) = delete;
    };

    void Visit(void* boxedHandle, const std::string& path, unsigned depth, bool direct = false,
               bool alreadyInspected = false) {
        if (!boxedHandle || depth > 32 || visited >= 320) return;
        ++visited;
        if (reflect.objectClass(boxedHandle) != handleClass) return;
        Pinned handle(il, boxedHandle);
        auto* raw = handle.Raw();
        if (!raw || !il.ReadBool(validHandle, raw)) return;
        // GetJobType is null for ordinary mixers and clips.
        if (!alreadyInspected && jobs.size() < 24 && il.Invoke(getJobType, raw) == expectedJobType) {
            auto* data = il.ReadValue<void*>(getJobData, raw);
            GbbEvaluationJobSnapshot result{};
            result.size = sizeof(result);
            const auto status = data && snapshot ? snapshot(data, animator, transforms.data(),
                static_cast<uint32_t>(transforms.size()), &result) : GBB_E_UNAVAILABLE;
            jobs.push_back(Describe(path, status, result));
            if (status == GBB_OK && path == "root/1") sharedSwingRoots[0] = {result.job_key, result.dynamic_key};
            if (status == GBB_OK && path == "root/4") sharedSwingRoots[1] = {result.job_key, result.dynamic_key};
            if (status == GBB_OK && result.dynamic_key && cacheSnapshot && caches && caches->size() < 6 &&
                std::none_of(caches->begin(), caches->end(), [&](const auto& cache) {
                    return cache.dynamic_key == result.dynamic_key;
                })) {
                GbbEvaluationCacheSnapshot cache{};
                cache.size = sizeof(cache);
                if (cacheSnapshot(data, &cache) == GBB_OK && cache.dynamic_key == result.dynamic_key)
                    caches->push_back(cache);
            }
        }
        if (direct) return;
        const int count = std::clamp(il.ReadValue<int>(inputCount, raw, 0), 0, 64);
        for (int i = 0; i < count && visited < 320; ++i) {
            void* args[]{&i};
            Visit(il.Invoke(getInput, raw, args), path + '/' + std::to_string(i), depth+1);
        }
    }

    static std::string Vector(const GbbVector3& v, bool valid) {
        if (!valid) return "null";
        return '[' + std::to_string(v.x) + ',' + std::to_string(v.y) + ',' + std::to_string(v.z) + ']';
    }
    static std::string Describe(const std::string& path, int status, const GbbEvaluationJobSnapshot& result) {
        std::string json = std::string(R"({"path":)") + ExternalPackages::JsonString(path) +
            R"(,"status":)" + std::to_string(status) +
            R"(,"jobKey":")" + std::to_string(result.job_key) + '"' +
            R"(,"dynamicKey":")" + std::to_string(result.dynamic_key) + '"' +
            R"(,"swingTime":)" + (result.valid_time ? std::to_string(result.swing_time) : "null") +
            R"(,"boneCache":[)";
        for (size_t i = 0; i < GBB_EVAL_BONES; ++i) {
            if (i) json += ',';
            const auto& bone = result.bones[i];
            if (!(bone.valid_mask & 1u)) { json += "null"; continue; }
            json += std::string(R"({"index":)") + std::to_string(bone.index) +
                R"(,"childIndex":)" + std::to_string(bone.child_index) +
                R"(,"contacts":)" + std::to_string(bone.contacts) +
                R"(,"cachedParent":)" + Vector(bone.cached_parent, bone.valid_mask & 4u) +
                R"(,"cachedSelf":)" + Vector(bone.cached_self, bone.valid_mask & 8u) +
                R"(,"childSpeed":)" + Vector(bone.speed, bone.valid_mask & 16u) + '}';
        }
        return json + "]}";
    }

public:
    std::array<GbbSwingIsolationTarget, 2> SharedSwingRoots() const { return sharedSwingRoots; }
    static constexpr size_t MaxSwingRoots = 8;
    std::array<GbbSwingIsolationTarget, MaxSwingRoots> FindSwingRoots(void* player) {
        if (!player || !reflect.objectClass || !graphClass || !expectedJobType || !getRoot ||
            !getJobType || !getJobData || !isValid || !validHandle || !snapshot) return {};
        auto* getter = il.classGetMethod(reflect.objectClass(player), "GetPlayableGraph", 0);
        if (returnType(getter) != graphClass) return {};
        Pinned graph(il, il.Invoke(getter, player));
        auto* raw = graph.Raw();
        if (!raw || !il.ReadBool(isValid, raw)) return {};
        const int roots = il.ReadValue<int>(il.classGetMethod(graphClass, "GetRootPlayableCount", 0), raw);
        if (roots < 1 || roots > 64) return {};
        const auto node = [&](int index) -> GbbSwingIsolationTarget {
            void* args[]{&index};
            Pinned handle(il, il.Invoke(getRoot, raw, args));
            auto* value = handle.Raw();
            if (!value || !il.ReadBool(validHandle, value) || il.Invoke(getJobType, value) != expectedJobType) return {};
            auto* data = il.ReadValue<void*>(getJobData, value);
            GbbEvaluationJobSnapshot result{};
            result.size = sizeof(result);
            return data && snapshot(data, nullptr, nullptr, 0, &result) == GBB_OK
                ? GbbSwingIsolationTarget{result.job_key, result.dynamic_key} : GbbSwingIsolationTarget{};
        };
        return {node(1), roots == 5 ? node(4) : GbbSwingIsolationTarget{}};
    }
    void CaptureCache(GbbSnapshotEvaluationCacheFn reader, std::vector<GbbEvaluationCacheSnapshot>* output) {
        cacheSnapshot = reader;
        caches = output;
    }

    StageEvaluationGraph(UnityIl2CppBridge& bridge, void* targetAnimator,
        const std::array<void*, GBB_EVAL_BONES>& targets, GbbSnapshotEvaluationJobFn read)
        : il(bridge), animator(targetAnimator), transforms(targets), snapshot(read) {
        const auto assembly = GetModuleHandleW(L"GameAssembly.dll");
        if (!assembly || !reflect.objectClass || !il.objectUnbox) return;
        methodReturn = reinterpret_cast<decltype(methodReturn)>(GetProcAddress(assembly, "il2cpp_method_get_return_type"));
        fromType = reinterpret_cast<decltype(fromType)>(GetProcAddress(assembly, "il2cpp_class_from_type"));
        graphClass = il.FindClass("UnityEngine.Playables", "PlayableGraph");
        handleClass = il.FindClass("UnityEngine.Playables", "PlayableHandle");
        auto* output = il.FindClass("UnityEngine.Playables", "PlayableOutput");
        auto* outputHandleClass = il.FindClass("UnityEngine.Playables", "PlayableOutputHandle");
        auto* job = il.FindClass("ActorAnimation", "CampusActorAnimationJob");
        if (!graphClass || !handleClass || !job) return;
        expectedJobType = il.typeGetObject(il.classGetType(job));
        getRoot = il.FindMethodWithParams(graphClass, "GetRootPlayableInternal", 1, "System.Int32");
        getOutput = il.FindMethodWithParams(graphClass, "GetOutput", 1, "System.Int32");
        outputHandle = output ? il.classGetMethod(output, "GetHandle", 0) : nullptr;
        outputSource = outputHandleClass ? il.classGetMethod(outputHandleClass, "GetSourcePlayable", 0) : nullptr;
        getInput = il.FindMethodWithParams(handleClass, "GetInputHandle", 1, "System.Int32");
        inputCount = il.classGetMethod(handleClass, "GetInputCount", 0);
        getJobType = il.classGetMethod(handleClass, "GetJobType", 0);
        getJobData = il.classGetMethod(handleClass, "GetJobData", 0);
        isValid = il.classGetMethod(graphClass, "IsValid", 0);
        validHandle = il.classGetMethod(handleClass, "IsValid", 0);
        if (returnType(getRoot) != handleClass) getRoot = nullptr;
        if (returnType(getInput) != handleClass) getInput = nullptr;
        if (!output || !outputHandleClass || returnType(getOutput) != output ||
            returnType(outputHandle) != outputHandleClass || returnType(outputSource) != handleClass)
            outputSource = nullptr;
    }

    std::string Read(void* owner, const char* getter) {
        if (!owner) return R"({"status":"owner_unavailable"})";
        if (!reflect.objectClass) return R"({"status":"reflection_unavailable"})";
        auto* method = il.classGetMethod(reflect.objectClass(owner), getter, 0);
        if (!graphClass || returnType(method) != graphClass) return R"({"status":"graph_getter_unavailable"})";
        return ReadBoxed(il.Invoke(method, owner));
    }

    std::string ReadField(void* owner, const char* name) {
        if (!owner) return R"({"status":"owner_unavailable"})";
        const auto module = GetModuleHandleW(L"GameAssembly.dll");
        const auto boxed = module ? reinterpret_cast<void*(*)(void*, void*)>(
            GetProcAddress(module, "il2cpp_field_get_value_object")) : nullptr;
        int kind{};
        auto* field = reflect.Field(owner, name, kind);
        if (!field || !boxed || !fromType || !reflect.fieldType ||
            fromType(reflect.fieldType(field)) != graphClass) return R"({"status":"graph_field_unavailable"})";
        return ReadBoxed(boxed(field, owner));
    }

    std::string ReadBoxed(void* boxed) {
        sharedSwingRoots = {};
        if (!expectedJobType || !getInput || !getJobType || !getJobData || !inputCount || !isValid || !validHandle ||
            (!getRoot && !outputSource)) {
            const char* missing = !expectedJobType ? "CampusActorAnimationJob" : !getInput ? "GetInputHandle" :
                !getJobType ? "GetJobType" : !getJobData ? "GetJobData" : !inputCount ? "GetInputCount" :
                !isValid ? "PlayableGraph.IsValid" : !validHandle ? "PlayableHandle.IsValid" : "graph entry";
            return std::string(R"({"status":"graph_methods_unavailable","missing":)") +
                ExternalPackages::JsonString(missing) + '}';
        }
        if (!boxed || reflect.objectClass(boxed) != graphClass) return R"({"status":"graph_unavailable"})";
        Pinned graph(il, boxed);
        auto* raw = graph.Raw();
        if (!raw || !il.ReadValue<bool>(isValid, raw)) return R"({"status":"graph_invalid"})";
        visited = 0;
        jobs.clear();
        const int roots = std::clamp(il.ReadValue<int>(il.classGetMethod(graphClass, "GetRootPlayableCount", 0), raw), 0, 64);
        const int outputs = std::clamp(il.ReadValue<int>(il.classGetMethod(graphClass, "GetOutputCount", 0), raw), 0, 64);
        // Inspect the root jobs before a large nested mixer can exhaust the traversal budget.
        for (int i = 0; getRoot && i < roots; ++i) {
            void* args[]{&i};
            Visit(il.Invoke(getRoot, raw, args), "root/" + std::to_string(i), 0, true);
        }
        for (int i = 0; outputSource && i < outputs && visited < 320; ++i) {
            void* args[]{&i};
            Pinned output(il, il.Invoke(getOutput, raw, args));
            Pinned handle(il, output.Raw() ? il.Invoke(outputHandle, output.Raw()) : nullptr);
            if (handle.Raw()) Visit(il.Invoke(outputSource, handle.Raw()), "output/" + std::to_string(i), 0);
        }
        for (int i = 0; getRoot && i < roots && visited < 320; ++i) {
            void* args[]{&i};
            Visit(il.Invoke(getRoot, raw, args), "root/" + std::to_string(i), 0, false, true);
        }
        std::string json = std::string(R"({"status":"read","roots":)") + std::to_string(roots) +
            R"(,"outputs":)" + std::to_string(outputs) + R"(,"visited":)" + std::to_string(visited) + R"(,"jobs":[)";
        for (size_t i = 0; i < jobs.size(); ++i) {
            if (i) json += ',';
            json += jobs[i];
        }
        return json + "]}";
    }
};
}
#endif
