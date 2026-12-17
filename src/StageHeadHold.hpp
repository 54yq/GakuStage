#pragma once
#include "ActorLayout.hpp"
#include "UnityStageRuntime.hpp"
#include "StageActorParameters.hpp"

namespace GakuStage {
class StageHeadHold {
    friend class StageFaceOwnership;
    using Vec = std::array<float, 3>;
    using Quat = std::array<float, 4>;
    struct Bone { void* handle; Vec position; Quat rotation; };
    struct Pose {
        int actor{};
        double time{};
        std::vector<Bone> bones;
        void* face{};
        std::vector<float> weights;
    };
    std::array<Pose, nativeActorSlots> poses;
    void *position{}, *rotation{}, *setPose{}, *alive{}, *animatorType{}, *faceType{};
    void *getChild{}, *getBone{}, *isHuman{}, *getWeightCount{}, *getWeight{}, *setWeight{};
    bool Exists(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && il.ReadValue<bool>(alive, nullptr, false, args);
    }

    void Release(UnityIl2CppBridge& il, Pose& pose) {
        for (const auto& bone : pose.bones) il.gcFree(bone.handle);
        if (pose.face) il.gcFree(pose.face);
        pose = {};
    }

    void CaptureBone(UnityIl2CppBridge& il, Pose& pose, void* bone) {
        if (!Exists(il, bone)) return;
        const auto xyz = il.ReadValue<Vec>(position, bone, {NAN, NAN, NAN});
        const auto q = il.ReadValue<Quat>(rotation, bone);
        if (!std::all_of(xyz.begin(), xyz.end(), [](float v) { return std::isfinite(v); }) ||
            !std::all_of(q.begin(), q.end(), [](float v) { return std::isfinite(v); }) || q == Quat{}) return;
        if (auto* handle = il.gcNew(bone, false)) pose.bones.push_back({handle, xyz, q});
    }

public:
    void* FindFaceModel(UnityIl2CppBridge& il, void* root) const {
        if (!root || !getChild || !faceType) return nullptr;
        auto* owner = il.Invoke(il.mComponentGetGo, root);
        void* args[]{faceType};
        return owner ? il.Invoke(getChild, owner, args) : nullptr;
    }

    int FaceWeightCount(UnityIl2CppBridge& il, void* face) const {
        return face && getWeightCount && getWeight && setWeight ?
            std::clamp(il.ReadValue<int>(getWeightCount, face, 0), 0, 512) : 0;
    }

    float ReadFaceWeight(UnityIl2CppBridge& il, void* face, int index) const {
        void* args[]{&index};
        return il.ReadValue<float>(getWeight, face, NAN, args);
    }

    bool ApplyFaceWeight(UnityIl2CppBridge& il, void* face, int index, float value, bool* changed = nullptr) const {
        if (changed) *changed = false;
        const auto actual = ReadFaceWeight(il, face, index);
        if (std::abs(actual - value) <= 0.001f) return true;
        void* args[]{&index, &value};
        const bool written = std::isfinite(actual) && il.InvokeSetter(setWeight, face, args);
        if (changed) *changed = written;
        return written;
    }

    std::vector<float> ReadFaceWeights(UnityIl2CppBridge& il, void* root) const {
        if (!root || !getChild || !faceType || !getWeightCount || !getWeight) return {};
        auto* owner = il.Invoke(il.mComponentGetGo, root);
        void* args[]{faceType};
        auto* face = owner ? il.Invoke(getChild, owner, args) : nullptr;
        const int count = face ? il.ReadValue<int>(getWeightCount, face, 0) : 0;
        if (count <= 0 || count > 512) return {};
        std::vector<float> values;
        values.reserve(count);
        for (int i = 0; i < count; ++i) {
            void* index[]{&i};
            values.push_back(il.ReadValue<float>(getWeight, face, NAN, index));
        }
        return values;
    }

    void Resolve(UnityIl2CppBridge& il) {
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* object = il.FindClass("UnityEngine", "Object");
        auto* animator = il.FindClass("UnityEngine", "Animator");
        auto* face = il.FindClass("VL.FaceSystem", "VLActorFaceModel");
        if (!transform || !object || !go) return;
        alive = il.classGetMethod(object, "op_Implicit", 1);
        position = il.classGetMethod(transform, "get_localPosition", 0);
        rotation = il.classGetMethod(transform, "get_localRotation", 0);
        setPose = il.FindMethodWithParams(transform, "SetLocalPositionAndRotation", 2, "Vector3", "Quaternion");
        getChild = il.FindMethodWithParams(go, "GetComponentInChildren", 1, "System.Type");
        if (animator) {
            animatorType = il.typeGetObject(il.classGetType(animator));
            getBone = il.FindMethodWithParams(animator, "GetBoneTransform", 1, "HumanBodyBones");
            isHuman = il.classGetMethod(animator, "get_isHuman", 0);
        }
        if (face) {
            faceType = il.typeGetObject(il.classGetType(face));
            getWeightCount = il.classGetMethod(face, "get_blendShapeLength", 0);
            getWeight = il.FindMethodWithParams(face, "GetBlendShapeWeight", 1, "Int32");
            setWeight = il.FindMethodWithParams(face, "SetBlendShapeWeight", 2, "Int32", "Single");
        }
    }

    void Clear(UnityIl2CppBridge& il) {
        for (auto& pose : poses) Release(il, pose);
    }
    void ClearSlot(UnityIl2CppBridge& il, size_t slot) { Release(il, poses[slot]); }

    unsigned Count() const {
        return static_cast<unsigned>(std::count_if(poses.begin(), poses.end(), [](const Pose& p) {
            return !p.bones.empty() || p.face;
        }));
    }

    void Refresh(UnityIl2CppBridge& il, size_t slot, int actor, double time, void* root, void* head) {
        auto& pose = poses[slot];
        if (pose.actor == actor && pose.time == time && (!pose.bones.empty() || pose.face)) return;
        Release(il, pose);
        pose.actor = actor;
        pose.time = time;
        if (!actor || !root || !alive || !position || !rotation || !setPose || !getChild) return;
        auto* owner = il.Invoke(il.mComponentGetGo, root);
        if (!owner) return;
        CaptureBone(il, pose, head);
        if (animatorType && getBone && isHuman) {
            void* args[]{animatorType};
            if (auto* animator = il.Invoke(getChild, owner, args); animator && il.ReadBool(isHuman, animator)) {
                int neck = 9; // UnityEngine.HumanBodyBones.Neck
                void* boneArgs[]{&neck};
                CaptureBone(il, pose, il.Invoke(getBone, animator, boneArgs));
            }
        }
        if (!faceType || !getWeightCount || !getWeight || !setWeight) return;
        void* args[]{faceType};
        auto* face = il.Invoke(getChild, owner, args);
        const int size = face ? il.ReadValue<int>(getWeightCount, face) : 0;
        if (size <= 0 || size > 512) return;
        pose.face = il.gcNew(face, false);
        if (!pose.face) return;
        pose.weights.reserve(size);
        for (int i = 0; i < size; ++i) {
            void* index[]{&i};
            pose.weights.push_back(il.ReadValue<float>(getWeight, face, NAN, index));
        }
    }

    void Apply(UnityIl2CppBridge& il, int actor = 0) {
        for (auto& pose : poses) {
            if (actor && pose.actor != actor) continue;
            for (auto& bone : pose.bones) {
                auto* target = il.gcTarget(bone.handle);
                if (!Exists(il, target)) continue;
                void* args[]{bone.position.data(), bone.rotation.data()};
                il.InvokeSetter(setPose, target, args);
            }
            auto* face = pose.face ? il.gcTarget(pose.face) : nullptr;
            if (!Exists(il, face)) continue;
            for (int i = 0, size = static_cast<int>(pose.weights.size()); i < size; ++i) {
                auto& value = pose.weights[i];
                if (!std::isfinite(value)) continue;
                void* index[]{&i};
                const auto actual = il.ReadValue<float>(getWeight, face, NAN, index);
                if (actual == value) continue;
                void* args[]{&i, &value};
                il.InvokeSetter(setWeight, face, args);
            }
        }
    }
};
}
