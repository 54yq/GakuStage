#pragma once
#include "UnityStageRuntime.hpp"
#include "ExternalPackages.hpp"
namespace GakuStage {
class StageFirstEvaluation {
    struct RotationValue {float x,y,z,w;};
    static constexpr std::array<std::string_view, 10> names{
        "LeftBackSideSkirt1_S", "LeftBackSideSkirt2_S",
        "LeftSideBackHair1_S", "LeftSideBackHair2_S",
        "LeftBackSideHair1_S", "LeftBackSideHair2_S",
        "LeftHair1_S", "LeftBackHair1_S", "RightHair1_S", "CenterBackHair1_S"
    };
    int actor_{};
    bool pending_{};
    const char* status_{"idle"};
    std::array<void*, 10> handles_{};
    void* localRotation_{};
    uint32_t found_{}, beforeValid_{}, afterValid_{};
    std::array<RotationValue, 10> before_{}, after_{};
    void Free(UnityIl2CppBridge& il) {
        for (auto*& handle : handles_) {
            if (handle) il.gcFree(handle);
            handle = nullptr;
        }
    }

    uint32_t Read(UnityIl2CppBridge& il, std::array<RotationValue, 10>& rotations) {
        uint32_t valid{};
        for (size_t i = 0; i < handles_.size(); ++i) {
            auto* transform = handles_[i] ? il.gcTarget(handles_[i]) : nullptr;
            if (!transform || !localRotation_) continue;
            auto& q = rotations[i];
            q = il.ReadValue<RotationValue>(localRotation_, transform);
            const auto norm = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
            if (norm >= .5f && norm <= 1.5f) valid |= 1u << i;
        }
        return valid;
    }

    static std::string Rotation(const RotationValue& q, bool valid) {
        if (!valid) return "null";
        return '[' + std::to_string(q.x) + ',' + std::to_string(q.y) + ',' +
            std::to_string(q.z) + ',' + std::to_string(q.w) + ']';
    }
public:
    bool Arm(int actor) {
        if(!actor || pending_) return false;
        *this={};
        actor_=actor;
        pending_ = true;
        status_ = "armed";
        return true;
    }
    int PendingActor() const { return pending_ ? actor_ : 0; }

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

    void Begin(UnityIl2CppBridge& il) { beforeValid_=Read(il,before_); }
    void Finish(UnityIl2CppBridge& il,bool evaluated) {
        if(evaluated) afterValid_=Read(il,after_);
        Free(il);
        status_=!evaluated?"evaluation_failed":!found_?"target_bones_unavailable":"captured";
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
            R"(,"actor":)" + std::to_string(actor_) + R"(,"source":"stage","bones":[)";
        bool first = true;
        for (size_t i = 0; i < names.size(); ++i) {
            const auto bit = 1u << i;
            if (!(found_ & bit)) continue;
            if (!first) json += ',';
            first = false;
            json += std::string(R"({"name":)") + ExternalPackages::JsonString(names[i]) +
                R"(,"index":)" + std::to_string(i) +
                R"(,"beforeTimeline":)" + Rotation(before_[i], beforeValid_ & bit) +
                R"(,"afterTimeline":)" + Rotation(after_[i], afterValid_ & bit) + '}';
        }
        return json + "]}";
    }
};
}
