#pragma once
#include "UnityStageRuntime.hpp"
#include "ExternalPackages.hpp"
#include <GakuBurstBridge.h>
#if __has_include(<GbbEvaluationTrace.h>)
#include <limits>

namespace GakuStage {
class StageSwingProbe {
    struct RootSample {
        int frame{};
        double time{};
        GbbVector3 before{}, evaluated{}, after{}, displacement{};
        GbbQuaternion rotation{};
        bool seek{};
        std::array<GbbQuaternion, 2> beforeTimeline{}, afterTimeline{}, beforeReset{}, afterReset{};
    };
    struct Sample {
        RootSample root;
        size_t bone{};
        GbbSwingStateSample state;
        GbbSwingInputSample input;
        GbbSwingStepSample steps;
    };
    GbbApiV3 api{};
    GbbSampleObservedSwingFn read{};
    GbbContext context{};
    void *frameCount{}, *getChild{}, *getBone{}, *getAnimatorType{}, *getTransform{};
    void *rootPosition{}, *rootRotation{}, *localPosition{}, *localRotation{}, *gravityGetter{};
    void *animatorHandle{};
    std::array<void*, 4> targets{};
    std::array<std::string, 2> sampledNames{};
    std::vector<Sample> rows;
    std::vector<RootSample> poseRows;
    const char* status = "idle";
    unsigned missed{};
    int actorId{}, maxFrames{}, frames{};
    bool active{};
    bool neutralSceneForces{};
    double from{}, to{};
    ULONGLONG deadline{};
    RootSample previous{};
    std::wstring bridgePath;
    std::array<std::string,2> lastReasons{};
    static constexpr std::array<const char*, 2> names{"LeftHair1_S", "LeftFrontJacket1_S"};
    static constexpr float invalid = std::numeric_limits<float>::quiet_NaN();
    GbbVector3 unityGravity{invalid,invalid,invalid};

    static std::string Number(double value) { return std::isfinite(value) ? std::to_string(value) : "null"; }
    static std::string Vector(const GbbVector3& v) {
        return '[' + Number(v.x) + ',' + Number(v.y) + ',' + Number(v.z) + ']';
    }
    static std::string Rotation(const GbbQuaternion& v) {
        return '[' + Number(v.x) + ',' + Number(v.y) + ',' + Number(v.z) + ',' + Number(v.w) + ']';
    }
    static std::string Text(const char* str) { return ExternalPackages::JsonString(str); }

    void ReadBoneRotations(UnityIl2CppBridge& il, std::array<GbbQuaternion, 2>& rotations) {
        for (size_t i = 0; i < rotations.size(); ++i) {
            auto* transform = targets[i+2] ? il.gcTarget(targets[i+2]) : nullptr;
            rotations[i] = transform ? il.ReadValue<GbbQuaternion>(localRotation, transform)
                                     : GbbQuaternion{invalid,invalid,invalid,invalid};
        }
    }

    bool Resolve(UnityIl2CppBridge& il, void* root) {
        if (!context) {
            auto* bridge = GetModuleHandleW(bridgePath.c_str());
            if (!bridge) {
                // The bridge owns process-lifetime detours. Keep it loaded after the probe stops.
                bridge = LoadLibraryExW(bridgePath.c_str(), nullptr,
                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
            }
            const auto getApi = bridge ? reinterpret_cast<GbbGetApiV3Fn>(GetProcAddress(bridge,"GakuBurstBridge_GetApi")) : nullptr;
            read = bridge ? reinterpret_cast<GbbSampleObservedSwingFn>(GetProcAddress(bridge,"GakuBurstBridge_SampleObservedSwing")) : nullptr;
            api = {};
            api.size = sizeof(api);
            api.version = GBB_API_VERSION_V3;
            if (!getApi || !read) {
                lastReasons[0] = bridge ? "bridge_export_missing" : "bridge_module_not_loaded";
                status = "observation_bridge_unavailable";
                return false;
            }
            const auto apiResult = getApi(GBB_API_VERSION_V3, &api);
            if (apiResult != GBB_OK || !api.create_context || !api.publish_context || !api.destroy_context) {
                lastReasons[0] = "bridge_api_result_" + std::to_string(apiResult);
                status = "observation_bridge_unavailable";
                return false;
            }
            const auto contextResult = api.create_context(&context);
            if (contextResult != GBB_OK) {
                lastReasons[0] = "bridge_context_result_" + std::to_string(contextResult);
                status = "observation_bridge_unavailable";
                return false;
            }
        }
        auto* time = il.FindClass("UnityEngine", "Time");
        auto* physics = il.FindClass("UnityEngine", "Physics");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* animator = il.FindClass("UnityEngine", "Animator");
        auto* dynamicBone = il.FindClass("ActorAnimation", "ActorSwingDynamicBone");
        if (!time || !transform || !go || !animator || !dynamicBone) return false;
        frameCount = il.classGetMethod(time, "get_frameCount", 0);
        gravityGetter = physics ? il.classGetMethod(physics, "get_gravity", 0) : nullptr;
        rootPosition = il.classGetMethod(transform, "get_position", 0);
        rootRotation = il.classGetMethod(transform, "get_rotation", 0);
        localPosition = il.classGetMethod(transform, "get_localPosition", 0);
        localRotation = il.classGetMethod(transform, "get_localRotation", 0);
        getChild = il.FindMethodWithParams(go, "GetComponentInChildren", 1, "System.Type");
        auto* getChildren = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        getBone = il.FindMethodWithParams(animator, "GetBoneTransform", 1, "HumanBodyBones");
        getAnimatorType = il.typeGetObject(il.classGetType(animator));
        auto* component = il.FindClass("UnityEngine", "Component");
        getTransform = component ? il.classGetMethod(component, "get_transform", 0) : nullptr;
        if (!frameCount || !rootPosition || !rootRotation || !localPosition || !localRotation || !getChild ||
            !getChildren || !getBone || !getAnimatorType || !getTransform) return false;
        auto* owner = il.Invoke(il.mComponentGetGo, root);
        if (!owner) return false;
        void* animatorArgs[]{getAnimatorType};
        auto* found = il.Invoke(getChild, owner, animatorArgs);
        if (!found || !(animatorHandle = il.gcNew(found, false))) return false;
        for (size_t i=0; i<2; ++i) {
            int id = i ? 0 : 10;
            void* args[]{&id};
            if (auto* bone = il.Invoke(getBone, found, args)) targets[i] = il.gcNew(bone, false);
        }
        bool inactive = false;
        void* dynamicArgs[]{il.typeGetObject(il.classGetType(dynamicBone)), &inactive};
        auto* children = dynamicArgs[0] ? il.Invoke(getChildren, owner, dynamicArgs) : nullptr;
        auto* pin = children ? il.gcNew(children, true) : nullptr;
        if (pin) {
            std::array<void*, 2> skirtTargets{};
            std::array<std::string, 2> skirtNames{};
            size_t skirtCount = 0;
            auto** items = reinterpret_cast<void**>(static_cast<char*>(children) + 32);
            for (uintptr_t i=0, size=std::min<uintptr_t>(il.arrayLength(children), 2048); i<size; ++i) {
                if (!items[i]) continue;
                const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, items[i]));
                for (size_t j=0; j<names.size(); ++j) {
                    const std::string_view expected(names[j]);
                    if (name != std::wstring(expected.begin(), expected.end()) || targets[j+2]) continue;
                    if (auto* target = il.Invoke(getTransform, items[i])) {
                        targets[j+2] = il.gcNew(target, false);
                        if (targets[j+2]) sampledNames[j] = expected;
                    }
                }
                if (skirtCount >= skirtTargets.size()) continue;
                std::wstring normalized = name;
                for (auto& ch : normalized) if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
                if (normalized.find(L"skirt") == std::wstring::npos) continue;
                if (!std::all_of(name.begin(), name.end(), [](wchar_t ch) { return ch > 0 && ch <= 0x7f; })) continue;
                if (auto* target = il.Invoke(getTransform, items[i])) {
                    if (auto* handle = il.gcNew(target, false)) {
                        skirtTargets[skirtCount] = handle;
                        auto& label = skirtNames[skirtCount++];
                        for (const auto ch : name) label.push_back(static_cast<char>(ch));
                    }
                }
            }
            if ((!targets[2] || !targets[3]) && skirtCount) {
                for (size_t i = 0; i < skirtCount; ++i) {
                    if (targets[i+2]) il.gcFree(targets[i+2]);
                    targets[i+2] = std::exchange(skirtTargets[i], nullptr);
                    sampledNames[i] = std::move(skirtNames[i]);
                }
            }
            for (auto* handle : skirtTargets) if (handle) il.gcFree(handle);
            il.gcFree(pin);
        }
        unityGravity = il.ReadValue<GbbVector3>(gravityGetter, nullptr, {invalid,invalid,invalid});
        status = "target_bones_unavailable";
        return targets[0] && targets[1] && (targets[2] || targets[3]);
    }

    std::string Describe(const Sample& sample) const {
        const auto& r = sample.root;
        const auto& data = sample.input;
        const auto& hit = sample.state;
        const auto property = [&](size_t i) { return (data.property_mask & (1u<<i)) ? Number(data.properties[i]) : "null"; };
        const auto state = [&](const GbbSwingBoneState& bone) {
            return std::string(R"({"speed":)") + Vector(bone.child_speed) + R"(,"contacts":)" + std::to_string(bone.hit_checks) +
                R"(,"contactNormal":)" + Vector(bone.contact_normal) + R"(,"usesGlobalWind":)" + std::to_string(bone.use_global_wind) + '}';
        };
        std::string result = std::string(R"({"frame":)") + std::to_string(r.frame) + R"(,"time":)" + Number(r.time) +
            R"(,"bone":)" + Text(sampledNames[sample.bone].c_str()) + R"(,"rootBefore":)" + Vector(r.before) +
            R"(,"rootAfterTimeline":)" + Vector(r.evaluated) + R"(,"rootAfter":)" + Vector(r.after) +
            R"(,"rootDelta":)" + Vector(r.displacement) + R"(,"rootRotation":)" + Rotation(r.rotation) +
            R"(,"boneBeforeTimeline":)" + Rotation(r.beforeTimeline[sample.bone]) +
            R"(,"boneAfterTimeline":)" + Rotation(r.afterTimeline[sample.bone]) +
            R"(,"boneAfterResetPhase":)" + Rotation(r.afterReset[sample.bone]) +
            R"(,"seek":)" + (r.seek ? "true" : "false") + R"(,"deltaTime":)" + Number(hit.delta_time) +
            R"(,"globalForce":[)" + property(0) + ',' + property(1) + ',' + property(2) + ']' +
            R"(,"windDirection":[)" + property(3) + ',' + property(4) + ',' + property(5) + ']' + R"(,"windPower":)" + property(6) +
            R"(,"propertySource":)" + Text(data.property_reason) + R"(,"anchorSource":)" + Text(data.anchor_reason) +
            R"(,"streamAnchor":)" + ((data.anchor_mask & 1u) ? Vector(data.stream_anchor[0]) : "null") +
            R"(,"cachedAnchor":)" + ((data.anchor_mask & 1u) ? Vector(data.cached_self[0]) : "null") +
            R"(,"before":)" + state(hit.before[0]) + R"(,"after":)" + state(hit.after[0]);
        for (size_t i=0; i<std::min<size_t>(sample.steps.count, GBB_SWING_STEP_LIMIT); ++i) {
            const auto& step = sample.steps.steps[i];
            if (step.phase != GBB_SWING_GLOBAL_FORCE_GATE || step.index != hit.before[0].index) continue;
            result += R"(,"resolvedGlobalForce":)" + Vector(step.force);
            break;
        }
        return result + '}';
    }

public:
    bool Arm(int actor, double start, double end, int limit, const std::wstring& pluginsDir, bool neutral) {
        if (active || pluginsDir.empty() || actor == 0 || !std::isfinite(start) || !std::isfinite(end) || start < 0.0 || end <= start ||
            end-start > 10.0 || limit < 1 || limit > 360) return false;
        bridgePath = (std::filesystem::path(pluginsDir) / L"GakuBurstBridge.dll").wstring();
        rows.clear(); poseRows.clear(); lastReasons = {}; sampledNames = {}; previous = {}; missed = 0; frames = 0;
        unityGravity = {invalid,invalid,invalid};
        actorId = actor; from = start; to = end; maxFrames = limit;
        neutralSceneForces = neutral;
        deadline = GetTickCount64() + 45000; active = true; status = "armed";
        return true;
    }
    int Actor() const { return actorId; }
    bool Active() const { return active; }

    void Stop(UnityIl2CppBridge& il, const char* reason) {
        if (!active && !context) return;
        if (context) api.destroy_context(std::exchange(context, 0));
        for (auto& target : targets) {
            if (target) il.gcFree(target);
            target = nullptr;
        }
        if (animatorHandle) il.gcFree(std::exchange(animatorHandle, nullptr));
        active = false;
        status = reason;
    }

    void BeforeEvaluate(UnityIl2CppBridge& il, void* controller, void* root, double time, bool seek) {
        if (!active) return;
        if (GetTickCount64() > deadline) return Stop(il, "timed_out");
        if (!controller || !root) return Stop(il, "actor_unbound");
        if (time < std::max(0.0, from - 3.0)) return;
        if (time > to && !previous.frame) return Stop(il, "window_already_passed");
        if (!animatorHandle && !Resolve(il, root))
            return Stop(il, status == std::string_view("armed") ? "unity_bindings_unavailable" : status);
        const auto frame = il.ReadValue<int>(frameCount, nullptr);
        if (frame <= 0 || frame == previous.frame) return;
        GbbFrame packet{};
        packet.size = sizeof(packet); packet.version = GBB_API_VERSION; packet.bone_count = 2;
        packet.actor = controller; packet.animator = il.gcTarget(animatorHandle);
        if (neutralSceneForces) packet.flags = GBB_FRAME_FILTER_AUTHORED_SCENE_FORCES;
        packet.clip_time = static_cast<float>(time); packet.unity_frame = frame;
        for (size_t i=0; i<2; ++i) {
            auto* transform = il.gcTarget(targets[i]);
            auto& bone = packet.bones[i];
            bone.transform = transform; bone.humanoid_id = i ? 0 : 10;
            bone.local_position = il.ReadValue<GbbVector3>(localPosition, transform);
            bone.local_rotation = il.ReadValue<GbbQuaternion>(localRotation, transform);
        }
        const auto published = api.publish_context(context, &packet);
        if (published != GBB_OK && published != GBB_PENDING) {
            lastReasons[0] = "publish_failed_" + std::to_string(published);
            return Stop(il, "bridge_publish_rejected");
        }
        const bool inWindow = previous.frame > 0 && previous.time >= from && previous.time <= to;
        for (size_t i=0; i<names.size(); ++i) {
            if (!targets[i+2]) continue;
            Sample sample{};
            sample.root = previous; sample.bone = i;
            sample.state.size = sizeof(sample.state); sample.input.size = sizeof(sample.input); sample.steps.size = sizeof(sample.steps);
            const auto result = read(context, controller, il.gcTarget(targets[i+2]), static_cast<uint32_t>(i), frame,
                &sample.state, &sample.input, &sample.steps);
            lastReasons[i] = sample.state.reason;
            if (!inWindow) continue;
            if (result == GBB_OK && sample.state.source_frame == previous.frame && sample.state.before_count &&
                sample.state.after_count && sample.state.before[0].index == sample.state.after[0].index) rows.push_back(sample);
            else ++missed;
        }
        if (inWindow) {
            poseRows.push_back(previous);
            ++frames;
        }
        if (time > to || frames >= maxFrames) return Stop(il, rows.empty() ? "no_matching_solver_samples" : "complete");
        const auto before = il.ReadValue<GbbVector3>(rootPosition, root, {invalid,invalid,invalid});
        const auto rotation = il.ReadValue<GbbQuaternion>(rootRotation, root, {invalid,invalid,invalid,invalid});
        const auto last = previous.after;
        const GbbVector3 delta = previous.frame ? GbbVector3{before.x-last.x,before.y-last.y,before.z-last.z}
                                                : GbbVector3{invalid,invalid,invalid};
        previous = {frame,time,before,{invalid,invalid,invalid},before,delta,rotation,seek};
        ReadBoneRotations(il, previous.beforeTimeline);
        status = "observing";
    }

    void AfterTimeline(UnityIl2CppBridge& il, void* root) {
        if (!active || !root || !previous.frame) return;
        previous.evaluated = il.ReadValue<GbbVector3>(rootPosition, root, {invalid,invalid,invalid});
        ReadBoneRotations(il, previous.afterTimeline);
    }

    void BeforeReset(UnityIl2CppBridge& il) {
        if (active && previous.frame) ReadBoneRotations(il, previous.beforeReset);
    }

    void AfterEvaluate(UnityIl2CppBridge& il, void* root) {
        if (!active || !root || !previous.frame) return;
        previous.after = il.ReadValue<GbbVector3>(rootPosition, root, {invalid,invalid,invalid});
        ReadBoneRotations(il, previous.afterReset);
    }

    std::string Report(size_t offset, size_t count) const {
        std::string result = std::string(R"({"status":)") + Text(status) + R"(,"actor":)" + std::to_string(actorId) +
            R"(,"neutralSceneForces":)" + (neutralSceneForces ? "true" : "false") +
            R"(,"unityPhysicsGravity":)" + Vector(unityGravity) + R"(,"sampleCount":)" + std::to_string(rows.size()) +
            R"(,"missedSamples":)" + std::to_string(missed) + R"(,"lastReasons":[)" + Text(lastReasons[0].c_str()) + ',' +
            Text(lastReasons[1].c_str()) + R"(],"samples":[)";
        const auto first = std::min(offset, rows.size());
        const auto end = first + std::min(count, rows.size() - first);
        for (size_t i=first; i<end; ++i) {
            if (i != first) result += ',';
            result += Describe(rows[i]);
        }
        result += R"(],"poseSamples":[)";
        const auto poseFirst = std::min(offset, poseRows.size());
        const auto poseEnd = poseFirst + std::min(count, poseRows.size() - poseFirst);
        for (size_t i = poseFirst; i < poseEnd; ++i) {
            if (i != poseFirst) result += ',';
            const auto& pose = poseRows[i];
            result += std::string(R"({"frame":)") + std::to_string(pose.frame) +
                R"(,"time":)" + Number(pose.time) + R"(,"rootBefore":)" + Vector(pose.before) +
                R"(,"rootAfterTimeline":)" + Vector(pose.evaluated) + R"(,"rootAfterPlacement":)" + Vector(pose.after) +
                R"(,"bones":[)";
            bool firstBone = true;
            for (size_t j = 0; j < sampledNames.size(); ++j) {
                if (sampledNames[j].empty()) continue;
                if (!firstBone) result += ',';
                firstBone = false;
                result += std::string(R"({"name":)") + Text(sampledNames[j].c_str()) +
                    R"(,"beforeTimeline":)" + Rotation(pose.beforeTimeline[j]) +
                    R"(,"afterTimeline":)" + Rotation(pose.afterTimeline[j]) +
                    R"(,"beforeResetPhase":)" + Rotation(pose.beforeReset[j]) +
                    R"(,"afterResetPhase":)" + Rotation(pose.afterReset[j]) + '}';
            }
            result += "]}";
        }
        return result + "]}";
    }
};
}
#else
namespace GakuStage {
class StageSwingProbe {
public:
    bool Arm(int, double, double, int, const std::wstring&, bool) { return false; }
    int Actor() const { return 0; }
    bool Active() const { return false; }
    void Stop(UnityIl2CppBridge&, const char*) {}
    void BeforeEvaluate(UnityIl2CppBridge&, void*, void*, double, bool) {}
    void AfterTimeline(UnityIl2CppBridge&, void*) {}
    void BeforeReset(UnityIl2CppBridge&) {}
    void AfterEvaluate(UnityIl2CppBridge&, void*) {}
    std::string Report(size_t, size_t) const { return R"({"status":"bridge_headers_unavailable"})"; }
};
}
#endif
