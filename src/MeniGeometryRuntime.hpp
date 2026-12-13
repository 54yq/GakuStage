#pragma once

#include "UnityStageRuntime.hpp"
#include "MeniStageTracks.hpp"
#include "StagePhotographyScene.hpp"
#include <limits>
#include <span>

namespace GakuStage::meni {
inline constexpr char bundle[] = "meni-shuki-rush-scene.bundle";
inline constexpr float sourceScale = 0.07795f;
inline constexpr float duration = 4805.f / 30.f;
using KineTexture::Quaternion;
using KineTexture::Vector3;

inline Vector3 StagePosition(const Vector3& anchor, float frame) {
    const auto p = source_vmd::Sample(meniRoot, frame).position;
    return {anchor.x + (-31.2703667f - p.x) * sourceScale,
            anchor.y + p.y * sourceScale,
            anchor.z + (87.4059677f + p.z) * sourceScale};
}

class GeometryRuntime {
    static constexpr std::array<const wchar_t*, 6> objects{
        L"Meni Shuki Rush Stage", L"StageDoor_iron_grate_l", L"StageDoor_iron_grate_r",
        L"StageAnimated_st_light_l_001", L"StageAnimated_moon", L"StageAnimated_star"};
    std::array<void*, objects.size()> transforms{};
    void* setWorldPosition = nullptr;
    void* setLocalPosition = nullptr;
    void* setWorldRotation = nullptr;
    void* setLocalRotation = nullptr;
    void* setShaderFloat = nullptr;
    Vector3 anchor{};
    std::array<int,4> placement{};
    float appliedFrame = -1.f;

    bool grade = false, mask = false;
    bool ShaderFrame(UnityIl2CppBridge& il, float frame, const char* name = "_GakuExternalStageLightFrame") {
        void* property = il.stringNew(name);
        if (!property || !setShaderFloat) return false;
        void* args[]{property, &frame};
        void* exception = nullptr;
        il.runtimeInvoke(setShaderFloat, nullptr, args, &exception);
        return exception == nullptr;
    }

    template<class T>
    bool Write(UnityIl2CppBridge& il, void* method, size_t index, T value) {
        if (!transforms[index]) return false;
        void* args[]{&value};
        return il.InvokeSetter(method, il.gcTarget(transforms[index]), args);
    }

public:
    void Effects(UnityIl2CppBridge& il, bool enabled, bool crossing) {
        if (grade != enabled && ShaderFrame(il, enabled ? 1.f : 0.f, "_GakuExternalStageGradeEnabled")) grade = enabled;
        if (mask != crossing && ShaderFrame(il, crossing ? 1.f : 0.f, "_GakuExternalStageForegroundMask")) mask = crossing;
    }
    void Place(const std::array<int,4>& values) {
        if (values == placement) return;
        placement = values;
        appliedFrame = -1;
    }
    Vector3 Anchor() const { return anchor; }
    bool Bound() const { return transforms[0] != nullptr; }

    void Reset(UnityIl2CppBridge& il) {
        if (Bound()) { Effects(il, false, false); ShaderFrame(il, 0.f); }
        for (void*& handle : transforms) {
            if (handle) il.gcFree(handle);
            handle = nullptr;
        }
        appliedFrame = -1.f;
    }

    bool Bind(UnityIl2CppBridge& il, int scene, const StagePhotographyInput& motion) {
        Reset(il);
        void* gameObject = il.FindClass("UnityEngine", "GameObject");
        void* transform = il.FindClass("UnityEngine", "Transform");
        void* shader = il.FindClass("UnityEngine", "Shader");
        if (!gameObject || !transform || !shader || !il.mObjectGetName || !motion.primaryActor) return false;
        void* getTransform = il.classGetMethod(gameObject, "get_transform", 0);
        void* getPosition = il.classGetMethod(transform, "get_position", 0);
        setWorldPosition = il.classGetMethod(transform, "set_position", 1);
        setLocalPosition = il.classGetMethod(transform, "set_localPosition", 1);
        setWorldRotation = il.classGetMethod(transform, "set_rotation", 1);
        setLocalRotation = il.classGetMethod(transform, "set_localRotation", 1);
        setShaderFloat = il.FindMethodWithParams(shader, "SetGlobalFloat", 2, "System.String", "System.Single");
        if (!getTransform || !getPosition || !setWorldPosition || !setLocalPosition ||
            !setWorldRotation || !setLocalRotation || !setShaderFloat) return false;

        void* actor = il.Invoke(il.mComponentGetGo, motion.primaryActor);
        if (!actor || il.ReadSceneHandle(actor) != motion.ownerScene) return false;
        void* actorTransform = il.Invoke(getTransform, actor);
        constexpr float invalid = std::numeric_limits<float>::quiet_NaN();
        anchor = il.ReadValue<Vector3>(getPosition, actorTransform, {invalid, invalid, invalid});
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        auto* findAnimator = il.FindMethodWithParams(gameObject, "GetComponentInChildren", 1, "System.Type");
        auto* getBone = il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones");
        void* typeArgs[]{animatorClass ? il.typeGetObject(il.classGetType(animatorClass)) : nullptr};
        auto* animator = typeArgs[0] && findAnimator ? il.Invoke(findAnimator, actor, typeArgs) : nullptr;
        int leftFoot = 5, rightFoot = 6;
        void* leftArgs[]{&leftFoot}, *rightArgs[]{&rightFoot};
        auto* left = animator && getBone ? il.Invoke(getBone, animator, leftArgs) : nullptr;
        auto* right = animator && getBone ? il.Invoke(getBone, animator, rightArgs) : nullptr;
        if (left && right) {
            const auto l = il.ReadValue<Vector3>(getPosition, left, {invalid, invalid, invalid});
            const auto r = il.ReadValue<Vector3>(getPosition, right, {invalid, invalid, invalid});
            const Vector3 feet{(l.x + r.x) * .5f, std::min(l.y, r.y), (l.z + r.z) * .5f};
            if (std::isfinite(feet.x) && std::isfinite(feet.y) && std::isfinite(feet.z)) anchor = feet;
        }
        if (!std::isfinite(anchor.x) || !std::isfinite(anchor.y) || !std::isfinite(anchor.z)) return false;

        void* type = il.typeGetObject(il.classGetType(gameObject));
        if (!type) return false;
        bool inactive = true;
        void* args[]{type, &inactive};
        void* array = il.Invoke(il.mFindObjectsOfType, nullptr, args);
        void* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return false;
        auto** entries = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        const auto count = il.arrayLength(array);
        for (uintptr_t i = 0; i < count; ++i) {
            void* object = entries[i];
            if (!object || il.ReadSceneHandle(object) != scene) continue;
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, object));
            const auto match = std::find(objects.begin(), objects.end(), name);
            if (match == objects.end()) continue;
            auto& handle = transforms[match - objects.begin()];
            if (!handle) {
                if (void* tr = il.Invoke(getTransform, object)) handle = il.gcNew(tr, false);
            }
        }
        il.gcFree(pin);
        if (std::all_of(transforms.begin(), transforms.end(), [](void* h) { return h != nullptr; }) &&
            Write(il, setWorldRotation, 0, Quaternion{0, 0, 0, 1}) && Tick(il, motion)) return true;
        Reset(il);
        return false;
    }

    bool Tick(UnityIl2CppBridge& il, const StagePhotographyInput& motion) {
        if (!Bound()) return false;
        const float time = std::isfinite(motion.sourceSeconds) ? motion.sourceSeconds : 0.f;
        const float frame = std::clamp(time, 0.f, duration) * 30.f;
        if (frame == appliedFrame) return true;
        const float yaw = placement[3] * .01745329252f;
        const auto p = StagePosition({}, frame);
        const float c = std::cos(yaw), s = std::sin(yaw);
        const Vector3 position{anchor.x + placement[0]*.01f + c*p.x + s*p.z,
            anchor.y + placement[1]*.01f + p.y, anchor.z + placement[2]*.01f - s*p.x + c*p.z};
        bool ok = ShaderFrame(il, frame) && Write(il, setWorldPosition, 0, position);
        if (appliedFrame < 0) ok = Write(il, setWorldRotation, 0,
            Quaternion{0, std::sin(yaw*.5f), 0, std::cos(yaw*.5f)}) && ok;
        const std::array<std::span<const source_vmd::BoneKey>, 2> doors{meniLeftDoor, meniRightDoor};
        for (size_t i = 0; i < doors.size(); ++i) {
            const auto q = source_vmd::Sample(doors[i], frame).rotation;
            ok = Write(il, setLocalRotation, i + 1, Quaternion{q.x, -q.y, -q.z, q.w}) && ok;
        }
        const std::array<std::span<const source_vmd::BoneKey>, 3> meshes{st_light_l_001, moon, star};
        for (size_t i = 0; i < meshes.size(); ++i) {
            const auto p = source_vmd::Sample(meshes[i], frame).position;
            ok = Write(il, setLocalPosition, i + 3, Vector3{-p.x, p.y, p.z}) && ok;
        }
        if (ok) appliedFrame = frame;
        return ok;
    }
};
}
