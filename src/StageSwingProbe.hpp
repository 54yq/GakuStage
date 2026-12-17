#pragma once
#include "UnityStageRuntime.hpp"
#include "ExternalPackages.hpp"

#include <limits>

namespace GakuStage {
// Observe the pose on either side of the Stage clock without changing it.
class StageSwingProbe {
    struct Position { float x,y,z; };
    struct RotationValue { float x,y,z,w; };
    struct RootSample {
        int frame{};
        double time{};
        Position before{}, evaluated{}, after{}, displacement{};
        RotationValue rotation{};
        bool seek{};
        float dt{};
        std::array<RotationValue, 8> beforeTimeline{}, afterTimeline{}, beforeReset{}, afterReset{};
    };
    void *frameCount{}, *getChild{}, *getBone{}, *getAnimatorType{}, *getTransform{};
    void *rootPosition{}, *rootRotation{}, *localPosition{}, *localRotation{}, *gravityGetter{};
    void *animatorHandle{};
    std::array<void*, 10> targets{};
    std::array<std::string, 8> sampledNames{};
    bool recording{};
    std::vector<RootSample> poseRows;
    const char* status = "idle";
    int actorId{}, maxFrames{}, frames{};
    bool active{};

    double from{}, to{};
    ULONGLONG deadline{};
    RootSample previous{};

    static constexpr std::array<const char*, 8> names{"LeftHair1_S","LeftFrontJacket1_S","LeftBackSideHair2_S","CenterBackHair1_S","LeftHipRibbon1_S","LeftHipRibbon2_S","LeftBackSideSkirtA7_S","LeftBackSideSkirtA8_S"};
    static constexpr float invalid = std::numeric_limits<float>::quiet_NaN();
    Position unityGravity{invalid,invalid,invalid};

    static std::string Number(double value) { return std::isfinite(value) ? std::to_string(value) : "null"; }
    static std::string Vector(const Position& v) {
        return '[' + Number(v.x) + ',' + Number(v.y) + ',' + Number(v.z) + ']';
    }
    static std::string Rotation(const RotationValue& v) {
        return '[' + Number(v.x) + ',' + Number(v.y) + ',' + Number(v.z) + ',' + Number(v.w) + ']';
    }
    static std::string Text(const char* str) { return ExternalPackages::JsonString(str); }

    void ReadBoneRotations(UnityIl2CppBridge& il, std::array<RotationValue, 8>& rotations) {
        for (size_t i = 0; i < rotations.size(); ++i) {
            auto* transform = targets[i+2] ? il.gcTarget(targets[i+2]) : nullptr;
            rotations[i] = transform ? il.ReadValue<RotationValue>(localRotation, transform)
                                     : RotationValue{invalid,invalid,invalid,invalid};
        }
    }

    bool Resolve(UnityIl2CppBridge& il, void* root) {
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
                    if (targets[i+2]) continue;
                    targets[i+2] = std::exchange(skirtTargets[i], nullptr);
                    sampledNames[i] = std::move(skirtNames[i]);
                }
            }
            for (auto* handle : skirtTargets) if (handle) il.gcFree(handle);
            il.gcFree(pin);
        }
        unityGravity = il.ReadValue<Position>(gravityGetter, nullptr, {invalid,invalid,invalid});
        status = "target_bones_unavailable";
        return targets[0] && targets[1] && std::any_of(targets.begin()+2,targets.end(),[](void* p){return p!=nullptr;});
    }

public:
    bool Arm(int actor,double start,double end,int limit) {
        if(active || !actor || !std::isfinite(start) || !std::isfinite(end) ||
           start<0 || end<=start || end-start>10 || limit<1 || limit>360) return false;
        poseRows.clear(); sampledNames={}; previous={}; frames=0; recording=false;
        unityGravity = {invalid,invalid,invalid};
        actorId = actor; from = start; to = end; maxFrames = limit;
        deadline = GetTickCount64() + 45000; active = true; status = "armed";
        return true;
    }
    int Actor() const { return actorId; }
    bool Active() const { return active; }

    void Stop(UnityIl2CppBridge& il, const char* reason) {
        if (!active) return;
        recording=false;
        for (auto& target : targets) {
            if (target) il.gcFree(target);
            target = nullptr;
        }
        if (animatorHandle) il.gcFree(std::exchange(animatorHandle, nullptr));
        active = false;
        status = reason;
    }

    void BeforeEvaluate(UnityIl2CppBridge& il,void* controller,void* root,double time,bool seek) {
        recording=false;
        if(!active) return;
        if(GetTickCount64()>deadline) return Stop(il,"timed_out");
        if(!controller || !root) return Stop(il,"actor_unbound");
        if(time<from) return;
        if(time>to) return Stop(il,poseRows.empty()?"window_already_passed":"complete");
        if(!animatorHandle && !Resolve(il,root)) return Stop(il,"target_bones_unavailable");
        int frame=il.ReadValue<int>(frameCount,nullptr);
        if(frame<=0 || frame==previous.frame) return;
        recording=true;
        const auto before = il.ReadValue<Position>(rootPosition, root, {invalid,invalid,invalid});
        const auto rotation = il.ReadValue<RotationValue>(rootRotation, root, {invalid,invalid,invalid,invalid});
        const auto last = previous.after;
        const Position delta = previous.frame ? Position{before.x-last.x,before.y-last.y,before.z-last.z}
                                                : Position{invalid,invalid,invalid};
        previous = {frame,time,before,{invalid,invalid,invalid},before,delta,rotation,seek};
        ReadBoneRotations(il, previous.beforeTimeline);
        status = "observing";
    }

    void AfterTimeline(UnityIl2CppBridge& il, void* root, float dt) {
        if (!recording || !root) return;
        previous.dt=dt;
        previous.evaluated = il.ReadValue<Position>(rootPosition, root, {invalid,invalid,invalid});
        ReadBoneRotations(il, previous.afterTimeline);
    }

    void BeforeReset(UnityIl2CppBridge& il) {
        if (recording) ReadBoneRotations(il, previous.beforeReset);
    }

    void AfterEvaluate(UnityIl2CppBridge& il, void* root) {
        if (!recording || !root) return;
        previous.after = il.ReadValue<Position>(rootPosition, root, {invalid,invalid,invalid});
        ReadBoneRotations(il, previous.afterReset);
        poseRows.push_back(previous);
        recording=false;
        if(++frames>=maxFrames || previous.time>=to) Stop(il,"complete");
    }

    std::string Report(size_t offset, size_t count) const {
        std::string result = std::string(R"({"status":)") + Text(status) + R"(,"actor":)" + std::to_string(actorId) +
            R"(,"source":"stage","unityPhysicsGravity":)" + Vector(unityGravity) +
            R"(,"sampleCount":)" + std::to_string(poseRows.size()) + R"(,"poseSamples":[)";
        const auto poseFirst = std::min(offset, poseRows.size());
        const auto poseEnd = poseFirst + std::min(count, poseRows.size() - poseFirst);
        for (size_t i = poseFirst; i < poseEnd; ++i) {
            if (i != poseFirst) result += ',';
            const auto& pose = poseRows[i];
            result += std::string(R"({"frame":)") + std::to_string(pose.frame) +
                R"(,"deltaTime":)" + Number(pose.dt) + R"(,"seek":)" + (pose.seek?"true":"false") + R"(,"time":)" + Number(pose.time) + R"(,"rootBefore":)" + Vector(pose.before) +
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
