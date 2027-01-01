#pragma once
#include "StageActorParameters.hpp"

namespace GakuStage {

class StagePhotographySettling {
    using Quat = std::array<float, 4>;
    static constexpr size_t sampleCount = 6;
    std::array<void*, sampleCount> bones{};
    std::array<Quat, sampleCount> previous{};
    void* localRotation{};
    int sampledFrame{-1};
    unsigned stableFrames{};
    bool hasPrevious{};

public:
    void Clear(UnityIl2CppBridge& il) {
        for (auto* bone : bones) if (bone) il.gcFree(bone);
        *this = {};
    }

    unsigned StableFrames() const { return stableFrames; }

    bool Capture(UnityIl2CppBridge& il, void* root, int* activeBones = nullptr) {
        if (activeBones) *activeBones = -1;
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* dynamicBone = il.FindClass("ActorAnimation", "ActorSwingDynamicBone");
        auto* owner = root ? il.Invoke(il.mComponentGetGo, root) : nullptr;
        if (!go || !component || !transform || !dynamicBone || !owner) return false;
        localRotation = il.classGetMethod(transform, "get_localRotation", 0);
        auto* getTransform = il.classGetMethod(component, "get_transform", 0);
        auto* children = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        bool inactive = false;
        void* args[]{il.typeGetObject(il.classGetType(dynamicBone)), &inactive};
        auto* array = children && getTransform && localRotation && args[0] ? il.Invoke(children, owner, args) : nullptr;
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return false;
        const auto count = il.arrayLength(array);
        if (activeBones) *activeBones = static_cast<int>(count);
        bool ok = count > 0 && count <= 2048;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        const auto wanted = std::min<uintptr_t>(count, bones.size());
        for (uintptr_t i = 0; ok && i < wanted; ++i) {
            auto* object = items[i * count / wanted];
            auto* bone = object ? il.Invoke(getTransform, object) : nullptr;
            bones[i] = bone && bone != root ? il.gcNew(bone, false) : nullptr;
            ok &= bones[i] != nullptr;
        }
        il.gcFree(pin);
        return ok;
    }

    bool Sample(UnityIl2CppBridge& il, int frame) {
        if (frame < 0 || frame == sampledFrame) return false;
        sampledFrame = frame;
        bool stable = hasPrevious;
        for (size_t i = 0; i < bones.size() && bones[i]; ++i) {
            auto* bone = il.gcTarget(bones[i]);
            const auto current = il.ReadValue<Quat>(localRotation, bone, {NAN, NAN, NAN, NAN});
            float dot = 0.f, currentNorm = 0.f, priorNorm = 0.f;
            for (size_t axis = 0; axis < current.size(); ++axis) {
                dot += previous[i][axis] * current[axis];
                currentNorm += current[axis] * current[axis];
                priorNorm += previous[i][axis] * previous[i][axis];
            }
            if (!(currentNorm > .5f && currentNorm < 1.5f)) {
                stableFrames = 0;
                hasPrevious = false;
                return false;
            }
            // Compare orientations, allowing ordinary low-amplitude movement.
            // cos(2 degrees / 2) squared also avoids q/-q sign changes.
            stable &= dot * dot >= .9996954f * currentNorm * priorNorm;
            previous[i] = current;
        }
        hasPrevious = true;
        stableFrames = stable ? stableFrames + 1 : 0;
        return stableFrames >= 3;
    }
};

} // namespace GakuStage

