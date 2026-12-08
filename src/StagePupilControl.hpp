#pragma once
#include "ActorLayout.hpp"
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class StagePupilControl {
    using Rotation = std::array<float, 4>;
    struct Eye { void* handle{}; Rotation sampled{}; };
    struct Pose { int actor{}; double time{}; std::array<Eye, 2> eyes{}; };
    std::array<Pose, nativeActorSlots> poses{};

    static void ReleasePose(UnityIl2CppBridge& il, Pose& pose) {
        for (auto& eye : pose.eyes) if (eye.handle) il.gcFree(eye.handle);
        pose = {};
    }
    void *getRotation{}, *setRotation{}, *alive{};
    unsigned lateWrites{};
    float maxLateDegrees{};

    bool Exists(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && il.ReadValue<bool>(alive, nullptr, false, args);
    }

public:
    void Resolve(UnityIl2CppBridge& il) {
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!transform || !object) return;
        getRotation = il.classGetMethod(transform, "get_localRotation", 0);
        setRotation = il.FindMethodWithParams(transform, "set_localRotation", 1, "Quaternion");
        alive = il.classGetMethod(object, "op_Implicit", 1);
    }

    static float RotationDifferenceDegrees(const Rotation& a, const Rotation& b) {
        double dot = 0.0, sizeA = 0.0, sizeB = 0.0;
        for (size_t i = 0; i < a.size(); ++i) {
            dot += static_cast<double>(a[i]) * b[i];
            sizeA += static_cast<double>(a[i]) * a[i];
            sizeB += static_cast<double>(b[i]) * b[i];
        }
        if (!std::isfinite(dot + sizeA + sizeB) || sizeA < .5f || sizeB < .5f) return NAN;
        const auto cosine = std::clamp(std::abs(dot) / std::sqrt(sizeA * sizeB), 0.0, 1.0);
        return static_cast<float>(std::acos(cosine) * (360.0 / 3.14159265358979323846));
    }

    void Capture(UnityIl2CppBridge& il, size_t slot, int actor, double time, bool seek,
                 const std::array<void*, 2>& transforms) {
        if (!getRotation || !setRotation || !alive) return;
        auto& pose = poses[slot];
        bool unchanged = !seek && pose.actor == actor && pose.time == time;
        for (size_t index = 0; index < transforms.size() && unchanged; ++index) {
            auto* handle = pose.eyes[index].handle;
            unchanged = (handle ? il.gcTarget(handle) : nullptr) == transforms[index];
        }
        if (unchanged) return;
        if (pose.actor != actor) ReleasePose(il, pose);
        pose.actor = actor;
        pose.time = time;
        for (size_t index = 0; index < transforms.size(); ++index) {
            auto& eye = pose.eyes[index];
            auto* target = transforms[index];
            if (eye.handle && il.gcTarget(eye.handle) != target) {
                il.gcFree(eye.handle);
                eye = {};
            }
            if (!Exists(il, target)) continue;
            const auto rotation = il.ReadValue<Rotation>(getRotation, target);
            if (!std::isfinite(RotationDifferenceDegrees(rotation, rotation))) continue;
            if (!eye.handle) eye.handle = il.gcNew(target, false);
            eye.sampled = rotation;
        }
    }

    void ApplyBeforeRender(UnityIl2CppBridge& il, int actor = 0) {
        for (auto& pose : poses) for (auto& eye : pose.eyes) {
            if (actor && pose.actor != actor) continue;
            auto* target = eye.handle ? il.gcTarget(eye.handle) : nullptr;
            if (!Exists(il, target)) continue;
            const auto actual = il.ReadValue<Rotation>(getRotation, target);
            const float degrees = RotationDifferenceDegrees(eye.sampled, actual);
            if (!std::isfinite(degrees) || degrees < .05f) continue;
            maxLateDegrees = std::max(maxLateDegrees, degrees);
            void* args[]{eye.sampled.data()};
            if (il.InvokeSetter(setRotation, target, args)) ++lateWrites;
        }
    }

    void Clear(UnityIl2CppBridge& il) {
        for (auto& pose : poses) ReleasePose(il, pose);
    }
    void ClearSlot(UnityIl2CppBridge& il, size_t slot) { ReleasePose(il, poses[slot]); }
    void Reset(UnityIl2CppBridge& il) { Clear(il); lateWrites = 0; maxLateDegrees = 0.f; }
    unsigned LateWrites() const { return lateWrites; }
    float MaxLateDegrees() const { return maxLateDegrees; }
};
}
