#pragma once
#include "StageActorParameters.hpp"

namespace GakuStage {

// A Photography actor already has an Avatar. Preserve it while using the
// Live descriptor, so Humanoid translation and the Swing job agree on scale.
class StageLiveHeight {
    using Vec = std::array<float, 3>;
    struct SkeletonBone {
        void *name, *parentName;
        Vec position;
        std::array<float, 4> rotation;
        Vec scale;
    };

    void *descriptor{}, *animator{}, *animation{}, *hips{}, *originalAvatar{}, *liveAvatar{};
    void *setFlag{}, *getAvatar{}, *setAvatar{}, *setLocalPosition{}, *setLocalScale{}, *setSwing{}, *destroy{};
    Vec originalPosition{}, originalScale{};

    static void* Method(UnityIl2CppBridge& il, void* type, const char* name, int argc = 0) {
        return type ? il.classGetMethod(type, name, argc) : nullptr;
    }

public:
    bool Apply(UnityIl2CppBridge& il, void* controller, void* actorAnimation, void* player, bool correctHeight) {
        const actor_parameter_probe::Reflection reflect;
        if (!reflect.objectClass) return false;
        auto* ownerType = il.FindClass("Campus.Common", "CampusActorController");
        auto* descriptorType = il.FindClass("Campus.Common", "CampusActorDescriptor");
        auto* data = il.Invoke(Method(il, ownerType, "get_descriptor"), controller);
        if (!data || reflect.objectClass(data) != descriptorType) return false;
        auto* flag = il.Invoke(Method(il, descriptorType, "get_correctSkeletonToCmmnHeight"), data);
        if (!flag || !il.objectUnbox(flag)) return false;
        const bool originalFlag = *static_cast<const bool*>(il.objectUnbox(flag));
        if (originalFlag == correctHeight) return true;
        if (!correctHeight) return false;

        auto* rig = il.Invoke(Method(il, il.FindClass("VL.Animation", "MotionDefinePlayer"), "get_animator"), player);
        auto* rigType = il.FindClass("UnityEngine", "Animator");
        auto* avatarType = il.FindClass("UnityEngine", "Avatar");
        auto* transformType = il.FindClass("UnityEngine", "Transform");
        auto* getBody = reflect.Object(controller, "_rootBody");
        auto* find = il.FindMethodWithParams(transformType, "Find", 1, "String");
        void* path[]{il.stringNew("Reference/Hips")};
        auto* bone = getBody && find ? il.Invoke(find, getBody, path) : nullptr;
        auto* getBone = il.FindMethodWithParams(rigType, "GetBoneTransform", 1, "HumanBodyBones");
        int hipsIndex = 0; // UnityEngine.HumanBodyBones.Hips
        void* boneArgs[]{&hipsIndex};
        if (!rig || !bone || il.Invoke(getBone, rig, boneArgs) != bone) return false;

        getAvatar = Method(il, rigType, "get_avatar");
        setAvatar = Method(il, rigType, "set_avatar", 1);
        auto* avatar = il.Invoke(getAvatar, rig);
        auto* description = il.Invoke(Method(il, avatarType, "get_humanDescription"), avatar);
        auto* descriptionType = il.FindClass("UnityEngine", "HumanDescription");
        auto* skeletonType = il.FindClass("UnityEngine", "SkeletonBone");
        auto* build = il.FindMethodWithParams(il.FindClass("UnityEngine", "AvatarBuilder"),
            "BuildHumanAvatar", 2, "GameObject", "HumanDescription");
        auto* arrayType = il.FindClass("System", "Array");
        auto* clone = Method(il, arrayType, "Clone");
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto setField = module ? reinterpret_cast<void(*)(void*, void*, void*)>(
            GetProcAddress(module, "il2cpp_field_set_value_object")) : nullptr;
        auto valueSize = module ? reinterpret_cast<int32_t(*)(void*, uint32_t*)>(
            GetProcAddress(module, "il2cpp_class_value_size")) : nullptr;
        auto fieldOffset = module ? reinterpret_cast<size_t(*)(void*)>(
            GetProcAddress(module, "il2cpp_field_get_offset")) : nullptr;
        auto* root = il.Invoke(il.mComponentGetGo, controller);
        auto* body = il.Invoke(il.mComponentGetGo, getBody);
        auto* getPosition = Method(il, transformType, "get_localPosition");
        auto* getScale = Method(il, transformType, "get_localScale");
        setLocalPosition = Method(il, transformType, "set_localPosition", 1);
        setLocalScale = Method(il, transformType, "set_localScale", 1);
        setFlag = Method(il, descriptorType, "set_correctSkeletonToCmmnHeight", 1);
        setSwing = Method(il, il.FindClass("Campus.Common", "CampusActorAnimation"), "ApplyActorSwingCmmnHeightCorrection", 1);
        auto* unityObject = il.FindClass("UnityEngine", "Object");
        destroy = il.FindMethodWithParams(unityObject, "Destroy", 1, "UnityEngine.Object");
        auto* correct = il.FindMethodWithParams(ownerType, "CorrectSkeleton", 2, "String", "GameObject");
        if (!description || reflect.objectClass(description) != descriptionType || !skeletonType || !avatar ||
            !setAvatar || !setFlag || !setSwing || !getPosition || !getScale || !setLocalPosition || !setLocalScale ||
            !build || !clone || !setField || !valueSize || !fieldOffset || !destroy || !root || !body || !correct)
            return false;

        // Verify the value-type layout before editing the private copy of the Avatar's skeleton.
        const auto member = [&](const char* name) { return reflect.getField ? reflect.getField(skeletonType, name) : nullptr; };
        auto *name = member("name"), *parent = member("parentName"), *pos = member("position"),
             *rot = member("rotation"), *scale = member("scale");
        uint32_t align{};
        if (!name || !parent || !pos || !rot || !scale || valueSize(skeletonType, &align) != sizeof(SkeletonBone)) return false;
        const auto base = fieldOffset(name);
        if (fieldOffset(parent) != base + offsetof(SkeletonBone, parentName) ||
            fieldOffset(pos) != base + offsetof(SkeletonBone, position) ||
            fieldOffset(rot) != base + offsetof(SkeletonBone, rotation) ||
            fieldOffset(scale) != base + offsetof(SkeletonBone, scale)) return false;
        int kind{};
        auto* skeletonField = reflect.Field(description, "skeleton", kind);
        if (!skeletonField || kind != 0x1d) return false; // IL2CPP_TYPE_SZARRAY
        void* source{};
        reflect.readField(description, skeletonField, &source);
        auto* copy = source ? il.Invoke(clone, source) : nullptr;
        const auto count = copy ? il.arrayLength(copy) : 0;
        if (!count || count > 4096) return false;
        auto* pin = il.gcNew(copy, true);
        if (!pin) return false;
        struct Pin { UnityIl2CppBridge& il; void* handle; ~Pin() { il.gcFree(handle); } } pinScope{il, pin};
        auto* bones = reinterpret_cast<SkeletonBone*>(static_cast<char*>(il.gcTarget(pin)) + 32);
        SkeletonBone* rest = nullptr;
        const auto boneName = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, bone));
        for (size_t i = 0; i < count; ++i) {
            if (LiveBundleMountRunner::ReadString(bones[i].name) != boneName) continue;
            if (rest) return false;
            rest = &bones[i];
        }
        const Vec invalid{NAN, NAN, NAN};
        const auto finite = [](const Vec& v) { return std::all_of(v.begin(), v.end(), [](float f) { return std::isfinite(f); }); };
        originalPosition = il.ReadValue<Vec>(getPosition, bone, invalid);
        originalScale = il.ReadValue<Vec>(getScale, bone, invalid);
        if (!rest || !finite(rest->position) || rest->position[1] <= 0.f || !finite(originalPosition) ||
            !finite(originalScale) || boneName.empty()) return false;

        descriptor = il.gcNew(data, false);
        animator = il.gcNew(rig, false);
        animation = il.gcNew(actorAnimation, false);
        hips = il.gcNew(bone, false);
        originalAvatar = il.gcNew(avatar, false);
        const bool saved = descriptor && animator && animation && hips && originalAvatar;
        bool enabled = true;
        void* flagArgs[]{&enabled};
        void* restArgs[]{rest->position.data()};
        void* correctArgs[]{il.stringNew("body"), body};
        if (!saved || !il.InvokeSetter(setFlag, data, flagArgs) || !il.InvokeSetter(setLocalPosition, bone, restArgs) ||
            !il.InvokeSetter(correct, controller, correctArgs)) {
            Restore(il);
            return false;
        }

        // CorrectSkeleton ran on the rest pose, avoiding the sampled seat/floor translations.
        rest->position = il.ReadValue<Vec>(getPosition, bone, invalid);
        rest->scale = il.ReadValue<Vec>(getScale, bone, invalid);
        setField(description, skeletonField, copy);
        void* buildArgs[]{root, il.objectUnbox(description)};
        auto* replacement = finite(rest->position) && finite(rest->scale) && rest->scale[1] > 0.f
            ? il.Invoke(build, nullptr, buildArgs) : nullptr;
        if (replacement) liveAvatar = il.gcNew(replacement, false);
        void* avatarArgs[]{replacement};
        if (!liveAvatar || !il.ReadBool(Method(il, avatarType, "get_isValid"), replacement) ||
            !il.ReadBool(Method(il, avatarType, "get_isHuman"), replacement) ||
            !il.InvokeSetter(setAvatar, rig, avatarArgs) || il.Invoke(getAvatar, rig) != replacement ||
            !il.InvokeSetter(setSwing, actorAnimation, flagArgs)) {
            if (replacement && !liveAvatar) {
                void* args[]{replacement};
                il.Invoke(destroy, nullptr, args);
            }
            Restore(il);
            return false;
        }
        return true;
    }

    void Restore(UnityIl2CppBridge& il) {
        const auto object = [&](void* handle) { return handle ? il.gcTarget(handle) : nullptr; };
        auto* live = object(liveAvatar);
        auto* rig = object(animator);
        auto* original = object(originalAvatar);
        if (live && rig && original && il.Invoke(getAvatar, rig) == live) {
            void* args[]{original};
            il.InvokeSetter(setAvatar, rig, args);
        }
        bool disable = false;
        void* flagArgs[]{&disable};
        if (auto* d = object(descriptor)) il.InvokeSetter(setFlag, d, flagArgs);
        if (auto* a = object(animation)) il.InvokeSetter(setSwing, a, flagArgs);
        if (auto* bone = object(hips)) {
            void* positionArgs[]{originalPosition.data()};
            void* scaleArgs[]{originalScale.data()};
            il.InvokeSetter(setLocalPosition, bone, positionArgs);
            il.InvokeSetter(setLocalScale, bone, scaleArgs);
        }
        if (live && (!rig || il.Invoke(getAvatar, rig) != live)) {
            void* args[]{live};
            il.Invoke(destroy, nullptr, args);
        }
        for (auto* handle : {descriptor, animator, animation, hips, originalAvatar, liveAvatar})
            if (handle) il.gcFree(handle);
        *this = {};
    }
};

} // namespace GakuStage
