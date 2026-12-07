#pragma once
#include "UnityStageRuntime.hpp"
#include "ExternalPackages.hpp"
#include "StageEvaluationGraph.hpp"
#include <GakuBurstBridge.h>
#if __has_include(<GbbEvaluationTrace.h>)
#include <GbbEvaluationTrace.h>
#include <filesystem>

namespace GakuStage {
class StageFirstEvaluation {
    static constexpr std::array<std::string_view, GBB_EVAL_BONES> names{
        "LeftBackSideSkirt1_S", "LeftBackSideSkirt2_S",
        "LeftSideBackHair1_S", "LeftSideBackHair2_S",
        "LeftBackSideHair1_S", "LeftBackSideHair2_S",
        "LeftHair1_S", "LeftBackHair1_S", "RightHair1_S", "CenterBackHair1_S"
    };
    static constexpr std::array<const char*, 4> phases{
        "quartzEntry", "quartzExit", "swingEntry", "swingExit"
    };
    int actor_{};
    bool pending_{};
    const char* status_{"idle"};
    std::array<void*, GBB_EVAL_BONES> handles_{};
    void* localRotation_{};
    GbbContext context_{};
    GbbBeginEvaluationTraceFn begin_{};
    GbbEndEvaluationTraceFn end_{};
    bool bypassSharedSwing_{};
    float testDelta_{};
    GbbEndSwingClockTestFn endClock_{};
    int clockResult_{GBB_E_UNAVAILABLE};
    uint32_t clockOverrides_{};
    GbbEndSwingIsolationFn endIsolation_{};
    std::array<GbbSwingIsolationTarget, 2> isolationPair_{};
    int isolationResult_{GBB_E_UNAVAILABLE};
    uint32_t skippedJobs_{};
    int beginResult_{GBB_E_UNAVAILABLE}, endResult_{GBB_E_UNAVAILABLE};
    uint32_t found_{}, beforeValid_{}, afterValid_{};
    std::array<GbbQuaternion, GBB_EVAL_BONES> before_{}, after_{};
    GbbEvaluationTrace trace_{};
    std::string photoBeforeBinding_{"null"}, photoBeforeEvaluate_{"null"}, stageBeforeEvaluate_{"null"};
    std::string initializerBeforeBinding_{"null"}, initializerBeforeEvaluate_{"null"};
    std::vector<GbbEvaluationCacheSnapshot> cacheBeforeBinding_, cacheBeforeEvaluate_;

    void Free(UnityIl2CppBridge& il) {
        for (auto*& handle : handles_) {
            if (handle) il.gcFree(handle);
            handle = nullptr;
        }
    }

    uint32_t Read(UnityIl2CppBridge& il, std::array<GbbQuaternion, GBB_EVAL_BONES>& rotations) {
        uint32_t valid{};
        for (size_t i = 0; i < handles_.size(); ++i) {
            auto* transform = handles_[i] ? il.gcTarget(handles_[i]) : nullptr;
            if (!transform || !localRotation_) continue;
            auto& q = rotations[i];
            q = il.ReadValue<GbbQuaternion>(localRotation_, transform);
            const auto norm = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
            if (norm >= .5f && norm <= 1.5f) valid |= 1u << i;
        }
        return valid;
    }

    static std::string Rotation(const GbbQuaternion& q, bool valid) {
        if (!valid) return "null";
        return '[' + std::to_string(q.x) + ',' + std::to_string(q.y) + ',' +
            std::to_string(q.z) + ',' + std::to_string(q.w) + ']';
    }
    static std::string Vector(const GbbVector3& v, bool valid) {
        if (!valid) return "null";
        return '[' + std::to_string(v.x) + ',' + std::to_string(v.y) + ',' + std::to_string(v.z) + ']';
    }

    std::string MatchedCache(const std::vector<GbbEvaluationCacheSnapshot>& caches, size_t event, size_t bone) const {
        const auto& entry = trace_.details[event].bones[bone];
        if (!(entry.valid_mask & 1u) || entry.index < 0) return "null";
        const auto cache = std::find_if(caches.begin(), caches.end(), [&](const auto& value) {
            return value.dynamic_key == trace_.dynamic_keys[event];
        });
        if (cache == caches.end() || static_cast<uint32_t>(entry.index) >= cache->count) return "null";
        const auto& row = cache->rows[entry.index];
        if (!(row.valid_mask & 1u) || row.index != entry.index || row.child_index != entry.child_index) return "null";
        return std::string(R"({"contacts":)") + std::to_string(row.contacts) +
            R"(,"cachedParent":)" + Vector(row.cached_parent, row.valid_mask & 4u) +
            R"(,"cachedSelf":)" + Vector(row.cached_self, row.valid_mask & 8u) +
            R"(,"childSpeed":)" + Vector(row.speed, row.valid_mask & 16u) + '}';
    }

public:
    bool Arm(int actor, bool bypassSharedSwing, float testDelta) {
        if (!actor || pending_ || context_) return false;
        *this = {};
        actor_ = actor;
        bypassSharedSwing_ = bypassSharedSwing;
        testDelta_ = testDelta;
        pending_ = true;
        status_ = "armed";
        return true;
    }
    int PendingActor() const { return pending_ ? actor_ : 0; }

    void InspectGraphs(UnityIl2CppBridge& il, void* animation, void* director, void* root,
                       const std::wstring& pluginsDir, bool beforeBinding) {
        const auto path = (std::filesystem::path(pluginsDir) / L"GakuBurstBridge.dll").wstring();
        auto* bridge = GetModuleHandleW(path.c_str());
        const auto snapshot = bridge ? reinterpret_cast<GbbSnapshotEvaluationJobFn>(
            GetProcAddress(bridge, "GakuBurstBridge_SnapshotEvaluationJob")) : nullptr;
        const auto snapshotCache = bridge ? reinterpret_cast<GbbSnapshotEvaluationCacheFn>(
            GetProcAddress(bridge, "GakuBurstBridge_SnapshotEvaluationCache")) : nullptr;
        const actor_parameter_probe::Reflection reflect;
        auto* player = reflect.Object(animation, "_animationPlayer");
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        auto* go = root ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        void* args[]{animatorClass ? il.typeGetObject(il.classGetType(animatorClass)) : nullptr};
        auto* animator = go && args[0] ? il.Invoke(il.FindMethodWithParams(goClass,
            "GetComponentInChildren", 1, "System.Type"), go, args) : nullptr;
        auto* initializerClass = il.FindClass("ActorAnimation", "ActorAnimationSimpleInitializer");
        void* initializerArgs[]{initializerClass ? il.typeGetObject(il.classGetType(initializerClass)) : nullptr};
        auto* initializer = go && initializerArgs[0] ? il.Invoke(il.FindMethodWithParams(goClass,
            "GetComponentInChildren", 1, "System.Type"), go, initializerArgs) : nullptr;
        std::array<void*, GBB_EVAL_BONES> transforms{};
        for (size_t i = 0; i < handles_.size(); ++i)
            if (handles_[i]) transforms[i] = il.gcTarget(handles_[i]);
        StageEvaluationGraph reader(il, animator, transforms, snapshot);
        reader.CaptureCache(snapshotCache, beforeBinding ? &cacheBeforeBinding_ : &cacheBeforeEvaluate_);
        auto photo = reader.Read(player, "GetPlayableGraph");
        if (!beforeBinding && (bypassSharedSwing_ || testDelta_ > 0)) isolationPair_ = reader.SharedSwingRoots();
        reader.CaptureCache(nullptr, nullptr);
        auto initializerGraph = reader.ReadField(initializer, "_graph");
        if (beforeBinding) {
            photoBeforeBinding_ = std::move(photo);
            initializerBeforeBinding_ = std::move(initializerGraph);
        } else {
            photoBeforeEvaluate_ = std::move(photo);
            initializerBeforeEvaluate_ = std::move(initializerGraph);
            stageBeforeEvaluate_ = reader.Read(director, "get_playableGraph");
        }
    }

    void Prepare(UnityIl2CppBridge& il, void* root) {
        pending_ = false;
        status_ = "target_bones_unavailable";
        if (!root) return;
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* dynamicBone = il.FindClass("ActorAnimation", "ActorSwingDynamicBone");
        if (!go || !component || !transform || !dynamicBone) return;
        auto* owner = il.Invoke(il.mComponentGetGo, root);
        auto* getChildren = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        auto* getTransform = il.classGetMethod(component, "get_transform", 0);
        localRotation_ = il.classGetMethod(transform, "get_localRotation", 0);
        if (!owner || !getChildren || !getTransform || !localRotation_) return;
        bool inactive = false;
        void* args[]{il.typeGetObject(il.classGetType(dynamicBone)), &inactive};
        auto* array = args[0] ? il.Invoke(getChildren, owner, args) : nullptr;
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        uint32_t duplicates{};
        for (uintptr_t i = 0, count = std::min<uintptr_t>(il.arrayLength(array), 2048); i < count; ++i) {
            if (!items[i]) continue;
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, items[i]));
            for (size_t j = 0; j < names.size(); ++j) {
                const auto expected = names[j];
                if (name.size() != expected.size() || !std::equal(name.begin(), name.end(), expected.begin()) ||
                    (duplicates & (1u << j))) continue;
                if (handles_[j]) {
                    il.gcFree(handles_[j]);
                    handles_[j] = nullptr;
                    found_ &= ~(1u << j);
                    duplicates |= 1u << j;
                } else if (auto* bone = il.Invoke(getTransform, items[i])) {
                    handles_[j] = il.gcNew(bone, false);
                    if (handles_[j]) found_ |= 1u << j;
                }
            }
        }
        il.gcFree(pin);
        if (!found_) return;
        status_ = "prepared";
    }

    void Begin(UnityIl2CppBridge& il, GbbContext context, const std::wstring& pluginsDir) {
        beforeValid_ = Read(il, before_);
        if (!found_ || !context) return;
        const auto path = (std::filesystem::path(pluginsDir) / L"GakuBurstBridge.dll").wstring();
        auto* bridge = GetModuleHandleW(path.c_str());
        if (bridge) {
            begin_ = reinterpret_cast<GbbBeginEvaluationTraceFn>(GetProcAddress(bridge, "GakuBurstBridge_BeginEvaluationTrace"));
            end_ = reinterpret_cast<GbbEndEvaluationTraceFn>(GetProcAddress(bridge, "GakuBurstBridge_EndEvaluationTrace"));
        }
        if (!begin_ || !end_) return;
        std::array<void*, GBB_EVAL_BONES> transforms{};
        for (size_t i = 0; i < handles_.size(); ++i)
            if (handles_[i]) transforms[i] = il.gcTarget(handles_[i]);
        beginResult_ = begin_(context, transforms.data(), static_cast<uint32_t>(transforms.size()));
        if (beginResult_ == GBB_OK) context_ = context;
        const auto& first = isolationPair_[0];
        const auto& second = isolationPair_[1];
        if (!context_ || !first.job_key || !second.job_key ||
            first.job_key == second.job_key || !first.dynamic_key || first.dynamic_key != second.dynamic_key) return;
        if (testDelta_ > 0.0f) {
            const auto beginClock = reinterpret_cast<GbbBeginSwingClockTestFn>(
                GetProcAddress(bridge, "GakuBurstBridge_BeginSwingClockTest"));
            const auto endClock = reinterpret_cast<GbbEndSwingClockTestFn>(
                GetProcAddress(bridge, "GakuBurstBridge_EndSwingClockTest"));
            if (beginClock && endClock) {
                clockResult_ = beginClock(second, testDelta_);
                if (clockResult_ == GBB_OK) endClock_ = endClock;
            }
            return;
        }
        if (!bypassSharedSwing_) return;
        const auto beginIsolation = reinterpret_cast<GbbBeginSwingIsolationFn>(
            GetProcAddress(bridge, "GakuBurstBridge_BeginSwingIsolation"));
        const auto endIsolation = reinterpret_cast<GbbEndSwingIsolationFn>(
            GetProcAddress(bridge, "GakuBurstBridge_EndSwingIsolation"));
        if (beginIsolation && endIsolation) {
            isolationResult_ = beginIsolation(isolationPair_.data(), static_cast<uint32_t>(isolationPair_.size()));
            if (isolationResult_ == GBB_OK) endIsolation_ = endIsolation;
        }
    }

    void Finish(UnityIl2CppBridge& il, bool evaluated) {
        if (endClock_) {
            clockOverrides_ = endClock_();
            endClock_ = nullptr;
        }
        if (endIsolation_) {
            skippedJobs_ = endIsolation_();
            endIsolation_ = nullptr;
        }
        if (context_) {
            trace_.size = sizeof(trace_);
            endResult_ = end_(context_, &trace_);
            context_ = 0;
        }
        if (evaluated) afterValid_ = Read(il, after_);
        Free(il);
        status_ = !evaluated ? "evaluation_failed" : !found_ ? "target_bones_unavailable" :
            (!begin_ || !end_) ? "bridge_context_or_exports_unavailable" :
            beginResult_ != GBB_OK ? "bridge_trace_not_armed" :
            endResult_ != GBB_OK ? "bridge_trace_read_failed" :
            trace_.count ? "captured" : "no_matching_job_calls";
    }

    void Clear(UnityIl2CppBridge& il) {
        Free(il);
        *this = {};
    }

    void BindingFailed(UnityIl2CppBridge& il) {
        Free(il);
        status_ = "binding_failed";
    }

    std::string Report() const {
        std::string json = std::string(R"({"status":)") + ExternalPackages::JsonString(status_) +
            R"(,"actor":)" + std::to_string(actor_) + R"(,"beginResult":)" + std::to_string(beginResult_) +
            R"(,"endResult":)" + std::to_string(endResult_) + R"(,"unityFrame":)" + std::to_string(trace_.unity_frame) +
            R"(,"quartzResult":)" + std::to_string(trace_.quartz_result) +
            R"(,"dropped":)" + std::to_string(trace_.dropped) +
            R"(,"bypassSharedSwing":)" + (bypassSharedSwing_ ? "true" : "false") +
            R"(,"isolationResult":)" + std::to_string(isolationResult_) +
            R"(,"skippedJobs":)" + std::to_string(skippedJobs_) +
            R"(,"testDeltaTime":)" + std::to_string(testDelta_) +
            R"(,"clockResult":)" + std::to_string(clockResult_) +
            R"(,"clockOverrides":)" + std::to_string(clockOverrides_) +
            R"(,"photographyBeforeBinding":)" + photoBeforeBinding_ +
            R"(,"photographyBeforeEvaluate":)" + photoBeforeEvaluate_ +
            R"(,"initializerBeforeBinding":)" + initializerBeforeBinding_ +
            R"(,"initializerBeforeEvaluate":)" + initializerBeforeEvaluate_ +
            R"(,"stageBeforeEvaluate":)" + stageBeforeEvaluate_ + R"(,"bones":[)";
        bool first = true;
        for (size_t i = 0; i < names.size(); ++i) {
            const auto bit = 1u << i;
            if (!(found_ & bit)) continue;
            if (!first) json += ',';
            first = false;
            json += std::string(R"({"name":)") + ExternalPackages::JsonString(names[i]) +
                R"(,"index":)" + std::to_string(i) + R"(,"streamBound":)" + (trace_.bound_mask & bit ? "true" : "false") +
                R"(,"beforeTimeline":)" + Rotation(before_[i], beforeValid_ & bit) +
                R"(,"afterTimeline":)" + Rotation(after_[i], afterValid_ & bit) + '}';
        }
        json += R"(],"events":[)";
        for (size_t e = 0; e < std::min<size_t>(trace_.count, GBB_EVAL_EVENTS); ++e) {
            const auto& event = trace_.events[e];
            const auto& detail = trace_.details[e];
            if (e) json += ',';
            json += std::string(R"({"phase":)") +
                ExternalPackages::JsonString(event.phase < phases.size() ? phases[event.phase] : "unknown") +
                R"(,"stream":)" + std::to_string(event.stream_id) + R"(,"thread":)" + std::to_string(event.thread_id) +
                R"(,"rotations":[)";
            for (size_t i = 0; i < names.size(); ++i) {
                if (i) json += ',';
                json += Rotation(event.rotation[i], event.valid_mask & (1u << i));
            }
            json += R"(],"job":)" + std::to_string(detail.job_id) +
                R"(,"jobKey":")" + std::to_string(trace_.job_keys[e]) + '"' +
                R"(,"dynamicKey":")" + std::to_string(trace_.dynamic_keys[e]) + '"' +
                R"(,"deltaTime":)" + (detail.valid_mask & 1 ? std::to_string(detail.delta_time) : "null") +
                R"(,"swingTime":)" + (detail.valid_mask & 2 ? std::to_string(detail.swing_time) : "null") +
                R"(,"callers":[)";
            for (size_t i = 0; i < std::min<size_t>(detail.stack_count, GBB_EVAL_STACK); ++i) {
                if (i) json += ',';
                const auto& site = detail.stack[i];
                const char* module = site.module == 1 ? "Burst" : site.module == 2 ? "UnityPlayer" :
                    site.module == 3 ? "GameAssembly" : "unknown";
                json += std::string(R"({"module":)") + ExternalPackages::JsonString(module) +
                    R"(,"rva":)" + std::to_string(site.rva) + '}';
            }
            json += R"(],"boneInputs":[)";
            for (size_t i = 0; i < names.size(); ++i) {
                if (i) json += ',';
                const auto& bone = detail.bones[i];
                if (!(bone.valid_mask & 1)) { json += "null"; continue; }
                json += std::string(R"({"index":)") + std::to_string(bone.index) +
                    R"(,"childIndex":)" + std::to_string(bone.child_index) +
                    R"(,"contacts":)" + std::to_string(bone.contacts) +
                    R"(,"streamAnchor":)" + Vector(bone.stream_anchor, bone.valid_mask & 2) +
                    R"(,"cachedParent":)" + Vector(bone.cached_parent, bone.valid_mask & 4) +
                    R"(,"cachedSelf":)" + Vector(bone.cached_self, bone.valid_mask & 8) +
                    R"(,"childSpeed":)" + Vector(bone.speed, bone.valid_mask & 16) +
                    R"(,"beforeBinding":)" + MatchedCache(cacheBeforeBinding_, e, i) +
                    R"(,"beforeEvaluate":)" + MatchedCache(cacheBeforeEvaluate_, e, i) + '}';
            }
            json += "]}";
        }
        return json + "]}";
    }
};
}
#else
namespace GakuStage {
class StageFirstEvaluation {
public:
    bool Arm(int, bool, float) { return false; }
    int PendingActor() const { return 0; }
    void InspectGraphs(UnityIl2CppBridge&, void*, void*, void*, const std::wstring&, bool) {}
    void Prepare(UnityIl2CppBridge&, void*) {}
    void Begin(UnityIl2CppBridge&, GbbContext, const std::wstring&) {}
    void Finish(UnityIl2CppBridge&, bool) {}
    void Clear(UnityIl2CppBridge&) {}
    void BindingFailed(UnityIl2CppBridge&) {}
    std::string Report() const { return R"({"status":"bridge_headers_unavailable"})"; }
};
}
#endif
