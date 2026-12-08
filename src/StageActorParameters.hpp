#pragma once
#include "UnityStageRuntime.hpp"
#include <shellapi.h>
#include "ExternalPackages.hpp"
#include <cmath>
#include <initializer_list>
#include <limits>
#include <string_view>

namespace GakuStage {
namespace actor_parameter_probe {

inline std::string Number(float value) {
    return std::isfinite(value) ? std::to_string(value) : "null";
}

inline std::string Text(const std::wstring& value) {
    if (value.empty()) return "null";
    const auto encoded = std::filesystem::path(value).u8string();
    return ExternalPackages::JsonString({reinterpret_cast<const char*>(encoded.data()), encoded.size()});
}

template<size_t Size>
std::string ReadVector(UnityIl2CppBridge& il, void* method, void* value) {
    if (!method || !value) return "null";
    std::array<float, Size> invalid;
    invalid.fill(std::numeric_limits<float>::quiet_NaN());
    const auto result = il.ReadValue(method, value, invalid);
    if (!std::all_of(result.begin(), result.end(), [](float v) { return std::isfinite(v); })) return "null";
    std::string json = "[";
    for (size_t i = 0; i < Size; ++i) {
        if (i) json += ',';
        json += Number(result[i]);
    }
    return json + ']';
}

struct Reflection {
    void* (*objectClass)(void*){};
    void* (*getField)(void*, const char*){};
    void* (*fieldType)(void*){};
    int (*typeCode)(void*){};
    void (*readField)(void*, void*, void*){};

    Reflection() {
        const auto module = GetModuleHandleW(L"GameAssembly.dll");
        if (!module) return;
        objectClass = reinterpret_cast<decltype(objectClass)>(GetProcAddress(module, "il2cpp_object_get_class"));
        getField = reinterpret_cast<decltype(getField)>(GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        fieldType = reinterpret_cast<decltype(fieldType)>(GetProcAddress(module, "il2cpp_field_get_type"));
        typeCode = reinterpret_cast<decltype(typeCode)>(GetProcAddress(module, "il2cpp_type_get_type"));
        readField = reinterpret_cast<decltype(readField)>(GetProcAddress(module, "il2cpp_field_get_value"));
    }

    void* Field(void* object, const char* fieldName, int& kind) const {
        const auto klass = object && objectClass ? objectClass(object) : nullptr;
        const auto field = klass && getField ? getField(klass, fieldName) : nullptr;
        const auto type = field && fieldType ? fieldType(field) : nullptr;
        if (!type || !typeCode || !readField) return nullptr;
        kind = typeCode(type);
        return field;
    }

    std::string Scalar(void* object, const char* fieldName) const {
        int kind = 0;
        const auto field = Field(object, fieldName, kind);
        if (!field) return "null";
        switch (kind) {
            case 0x02: { // IL2CPP_TYPE_BOOLEAN
                bool value{};
                readField(object, field, &value);
                return value ? "true" : "false";
            }
            case 0x08: { // IL2CPP_TYPE_I4
                int32_t value{};
                readField(object, field, &value);
                return std::to_string(value);
            }
            case 0x0c: { // IL2CPP_TYPE_R4
                float value{};
                readField(object, field, &value);
                return Number(value);
            }
            default: return "null";
        }
    }

    void* Object(void* owner, const char* fieldName) const {
        int kind = 0;
        const auto field = Field(owner, fieldName, kind);
        if (!field || (kind != 0x12 && kind != 0x1c)) return nullptr;
        void* value = nullptr;
        readField(owner, field, &value);
        return value;
    }
};

inline std::string ReadActorGraph(UnityIl2CppBridge& il, const Reflection& reflect, void* animation, void* animator) {
    auto* player = reflect.Object(animation, "_animationPlayer");
    if (!player) return R"({"playerPresent":false})";
    const auto module = GetModuleHandleW(L"GameAssembly.dll");
    const auto returnType = module ? reinterpret_cast<void*(*)(void*)>(
        GetProcAddress(module, "il2cpp_method_get_return_type")) : nullptr;
    const auto classFromType = module ? reinterpret_cast<void*(*)(void*)>(
        GetProcAddress(module, "il2cpp_class_from_type")) : nullptr;
    const auto assignable = module ? reinterpret_cast<bool(*)(void*, void*)>(
        GetProcAddress(module, "il2cpp_class_is_assignable_from")) : nullptr;
    auto* playerBase = il.FindClass("VL.Animation", "AnimationPlayerBase");
    auto* graphClass = il.FindClass("UnityEngine.Playables", "PlayableGraph");
    if (!returnType || !classFromType || !assignable || !reflect.objectClass || !playerBase || !graphClass ||
        !assignable(playerBase, reflect.objectClass(player))) return R"({"playerPresent":true,"graphReadable":false})";
    const auto hasReturnClass = [&](void* method, void* expected) {
        auto* type = method ? returnType(method) : nullptr;
        return type && expected && classFromType(type) == expected;
    };
    auto* getGraph = il.classGetMethod(playerBase, "GetPlayableGraph", 0);
    auto* validMethod = il.classGetMethod(graphClass, "IsValid", 0);
    if (!hasReturnClass(getGraph, graphClass) || !validMethod || !il.objectUnbox)
        return R"({"playerPresent":true,"graphReadable":false})";
    auto* boxed = il.Invoke(getGraph, player);
    auto* pin = boxed && reflect.objectClass(boxed) == graphClass ? il.gcNew(boxed, true) : nullptr;
    if (!pin) return R"({"playerPresent":true,"graphReadable":false})";
    auto* graph = il.objectUnbox(il.gcTarget(pin));
    const auto boolMethod = [&](void* method, void* object) {
        auto* value = il.Invoke(method, object);
        auto* raw = value ? il.objectUnbox(value) : nullptr;
        return raw ? (*static_cast<bool*>(raw) ? "true" : "false") : "null";
    };
    const std::string valid = graph ? boolMethod(validMethod, graph) : "null";
    std::string json = R"({"playerPresent":true,"graphReadable":true,"valid":)" + valid;
    if (valid == "true") {
        auto* playing = il.classGetMethod(graphClass, "IsPlaying", 0);
        auto* updateMode = il.classGetMethod(graphClass, "GetTimeUpdateMode", 0);
        auto* modeClass = il.FindClass("UnityEngine.Playables", "DirectorUpdateMode");
        json += std::string(R"(,"playing":)") + boolMethod(playing, graph);
        if (hasReturnClass(updateMode, modeClass))
            json += R"(,"updateMode":)" + std::to_string(il.ReadValue<int>(updateMode, graph, -1));
        auto* outputClass = il.FindClass("UnityEngine.Playables", "PlayableOutput");
        auto* animationOutput = il.FindClass("UnityEngine.Animations", "AnimationPlayableOutput");
        auto* animatorClass = il.FindClass("UnityEngine", "Animator");
        auto* getOutput = il.FindMethodWithParams(graphClass, "GetOutput", 1, "System.Int32");
        auto* convert = il.FindMethodWithParams(animationOutput, "op_Explicit", 1, "UnityEngine.Playables.PlayableOutput");
        auto* getTarget = animationOutput ? il.classGetMethod(animationOutput, "GetTarget", 0) : nullptr;
        if (hasReturnClass(getOutput, outputClass) && hasReturnClass(convert, animationOutput) &&
            hasReturnClass(getTarget, animatorClass)) {
            int first = 0;
            void* indexArgs[]{&first};
            auto* output = il.Invoke(getOutput, graph, indexArgs);
            auto* raw = output && reflect.objectClass(output) == outputClass ? il.objectUnbox(output) : nullptr;
            void* convertArgs[]{raw};
            auto* converted = raw ? il.Invoke(convert, nullptr, convertArgs) : nullptr;
            auto* animationOutputValue = converted && reflect.objectClass(converted) == animationOutput ?
                il.objectUnbox(converted) : nullptr;
            auto* target = animationOutputValue ? il.Invoke(getTarget, animationOutputValue) : nullptr;
            json += std::string(R"(,"firstOutputTargetsActorAnimator":)") +
                (target && animator ? (target == animator ? "true" : "false") : "null");
        }
    }
    il.gcFree(pin);
    return json + '}';
}

inline std::string ReadScalars(const Reflection& reflect, void* component, std::initializer_list<const char*> names) {
    if (!component) return "null";
    std::string output = "{";
    for (const auto name : names) {
        if (output.size() > 1) output += ',';
        output += ExternalPackages::JsonString(name) + ':' + reflect.Scalar(component, name);
    }
    return output + '}';
}

} // namespace actor_parameter_probe

// Run from the Unity thread against the actor roster held by Stage. These
// values describe the model components and sampled transforms. They do not
// include the transient Scene/Actor Swing force values inside AnimationStream.
struct StageSkeletonProbe {
    size_t offset{};
    size_t limit{};
};

inline std::string ReadStageActorParameters(UnityIl2CppBridge& il, void* controller, void* animation,
                                            void* rootTransform = nullptr, const StageSkeletonProbe* skeleton = nullptr) {
    using namespace actor_parameter_probe;
    if (!controller || !il.ready) return "null";
    Reflection reflect;
    const auto objectClass = il.FindClass("UnityEngine", "Object");
    const auto alive = objectClass ? il.classGetMethod(objectClass, "op_Implicit", 1) : nullptr;
    void* aliveArgs[]{controller};
    if (!alive || !il.ReadValue<bool>(alive, nullptr, false, aliveArgs)) return "null";

    const auto controllerClass = reflect.objectClass ? reflect.objectClass(controller) : nullptr;
    const auto descriptorGetter = controllerClass ? il.classGetMethod(controllerClass, "get_descriptor", 0) : nullptr;
    const auto descriptor = descriptorGetter ? il.Invoke(descriptorGetter, controller) : nullptr;
    const auto descriptorClass = descriptor && reflect.objectClass ? reflect.objectClass(descriptor) : nullptr;
    auto descriptorAsset = [&](const char* getter) -> std::string {
        const auto property = descriptorClass ? il.classGetMethod(descriptorClass, getter, 0) : nullptr;
        return property ? Text(LiveBundleMountRunner::ReadString(il.Invoke(property, descriptor))) : "null";
    };
    std::string json = "{\"body\":" + descriptorAsset("get_body") + ",\"face\":" + descriptorAsset("get_face") +
        ",\"hair\":" + descriptorAsset("get_hair");

    const auto gameObject = il.Invoke(il.mComponentGetGo, controller);
    const auto go = il.FindClass("UnityEngine", "GameObject");
    const auto transform = il.FindClass("UnityEngine", "Transform");
    const auto component = il.FindClass("UnityEngine", "Component");
    if (!rootTransform && gameObject && go) rootTransform = il.Invoke(il.classGetMethod(go, "get_transform", 0), gameObject);
    const auto getLocalPosition = transform ? il.classGetMethod(transform, "get_localPosition", 0) : nullptr;
    const auto getLocalRotation = transform ? il.classGetMethod(transform, "get_localRotation", 0) : nullptr;
    const auto getWorldPosition = transform ? il.classGetMethod(transform, "get_position", 0) : nullptr;
    const auto getWorldRotation = transform ? il.classGetMethod(transform, "get_rotation", 0) : nullptr;
    const auto getWorldScale = transform ? il.classGetMethod(transform, "get_lossyScale", 0) : nullptr;
    json += ",\"rootWorldPosition\":" + ReadVector<3>(il, getWorldPosition, rootTransform) +
        ",\"rootWorldRotation\":" + ReadVector<4>(il, getWorldRotation, rootTransform) +
        ",\"rootWorldScale\":" + ReadVector<3>(il, getWorldScale, rootTransform);
    if (!go || !component || !gameObject) return json + '}';

    const auto findChild = il.FindMethodWithParams(go, "GetComponentInChildren", 2, "System.Type", "Boolean");
    const auto findChildren = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
    bool includeInactive = false;
    auto children = [&](void* method, const char* ns, const char* name) -> void* {
        if (!method) return nullptr;
        const auto klass = il.FindClass(ns, name);
        const auto type = klass ? il.typeGetObject(il.classGetType(klass)) : nullptr;
        void* args[]{type, &includeInactive};
        return type ? il.Invoke(method, gameObject, args) : nullptr;
    };
    const auto animatorClass = il.FindClass("UnityEngine", "Animator");
    const auto animator = children(findChild, "UnityEngine", "Animator");
    const auto speedGetter = animatorClass ? il.classGetMethod(animatorClass, "get_speed", 0) : nullptr;
    const float speed = animator && speedGetter ? il.ReadValue<float>(speedGetter, animator, NAN) : NAN;
    json += ",\"animatorSpeed\":" + Number(speed);

    const auto humanGetter = animatorClass ? il.classGetMethod(animatorClass, "get_isHuman", 0) : nullptr;
    const auto boneGetter = animatorClass ? il.FindMethodWithParams(animatorClass, "GetBoneTransform", 1, "HumanBodyBones") : nullptr;
    const bool humanoid = animator && humanGetter && il.ReadBool(humanGetter, animator);
    auto bone = [&](int id) -> void* {
        void* args[]{&id};
        return humanoid && boneGetter ? il.Invoke(boneGetter, animator, args) : nullptr;
    };
    enum HumanBone { Hips = 0, LeftFoot = 5, RightFoot = 6, Neck = 9, Head = 10, LeftEye = 21, RightEye = 22 };
    const auto humanScale = animatorClass ? il.classGetMethod(animatorClass, "get_humanScale", 0) : nullptr;
    json += ",\"humanScale\":" + Number(humanoid ? il.ReadValue<float>(humanScale, animator, NAN) : NAN);
    json += ",\"leftFootWorldPosition\":" + ReadVector<3>(il, getWorldPosition, bone(LeftFoot)) +
        ",\"rightFootWorldPosition\":" + ReadVector<3>(il, getWorldPosition, bone(RightFoot));
    json += ",\"hipsWorldPosition\":" + ReadVector<3>(il, getWorldPosition, bone(Hips)) +
        ",\"neckLocalRotation\":" + ReadVector<4>(il, getLocalRotation, bone(Neck)) +
        ",\"headLocalRotation\":" + ReadVector<4>(il, getLocalRotation, bone(Head)) +
        ",\"leftEyeLocalRotation\":" + ReadVector<4>(il, getLocalRotation, bone(LeftEye)) +
        ",\"rightEyeLocalRotation\":" + ReadVector<4>(il, getLocalRotation, bone(RightEye));

    const auto getEffector = controllerClass ? il.classGetMethod(controllerClass, "GetCurrentCustomLookAtEffector", 0) : nullptr;
    auto* effector = getEffector ? il.Invoke(getEffector, controller) : nullptr;
    const auto animationClass = animation && reflect.objectClass ? reflect.objectClass(animation) : nullptr;
    if (!effector && animationClass) {
        const auto getLocalEffector = il.classGetMethod(animationClass, "get_CustomLookAtEffector", 0);
        if (getLocalEffector) effector = il.Invoke(getLocalEffector, animation);
    }
    json += ",\"gazeEffector\":" + ReadScalars(reflect, effector, {"eyesWeight", "isEnableLookAt", "useCustomTargetPosition"});
    const auto rig = reflect.Object(animation, "_actorAnimationRig");
    json += std::string(",\"actorAnimationRigPresent\":") + (rig ? "true" : "false");
    json += ",\"animationGraph\":" + ReadActorGraph(il, reflect, animation, animator);
    auto* componentRig = children(findChild, "ActorAnimation", "CampusActorAnimationRig");
    auto* rigAnimator = reflect.Object(componentRig, "_animator");
    auto* rigJob = reflect.Object(componentRig, "_job");
    auto* jobClass = il.FindClass("ActorAnimation", "CampusActorAnimationJob");
    const auto comparison = [](void* left, void* right) {
        return left && right ? (left == right ? "true" : "false") : "null";
    };
    json += std::string(R"(,"swingRig":{"componentPresent":)") + (componentRig ? "true" : "false") +
        R"(,"matchesAnimationRig":)" + comparison(componentRig, rig) +
        R"(,"animatorMatches":)" + comparison(rigAnimator, animator) +
        R"(,"jobPresent":)" + (rigJob ? "true" : "false") +
        R"(,"jobClassMatches":)" + comparison(rigJob && reflect.objectClass ? reflect.objectClass(rigJob) : nullptr, jobClass) + '}';
    const auto animParameter = children(findChild, "ActorAnimation", "ActorAnimationParameter");
    json += ",\"animationParameters\":" + ReadScalars(reflect, animParameter, {"weight", "modelingPoseWeight",
        "swingPowerWeight", "swingBreastPowerWeight", "rootWeight", "rootHorizontalWeight", "rootVerticalWeight", "prewarmCount"});
    const auto dynamicArray = children(findChildren, "ActorAnimation", "ActorSwingDynamicBone");
    const auto dynamicPin = dynamicArray ? il.gcNew(dynamicArray, true) : nullptr;
    json += ",\"dynamicBoneCount\":" + (dynamicPin ? std::to_string(il.arrayLength(dynamicArray)) : "null");
    json += ",\"dynamicBoneSamples\":[";
    if (dynamicPin) {
        constexpr std::array<std::wstring_view, 14> sampleNames{
            L"LeftHair1_S", L"RightHair1_S", L"CenterBackHair1_S", L"LeftFrontJacket1_S",
            L"RightFrontSideJacket1_S", L"LeftArmSleeve1_S", L"RightArmSleeve1_S",
            L"LeftBackSideSkirt1_S", L"LeftBackSideSkirt2_S", L"LeftSideBackHair1_S",
            L"LeftSideBackHair2_S", L"LeftBackHair1_S", L"LeftBackSideHair1_S", L"LeftBackSideHair2_S"
        };
        const auto getTransform = il.classGetMethod(component, "get_transform", 0);
        const auto getParent = transform ? il.classGetMethod(transform, "get_parent", 0) : nullptr;
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(dynamicArray) + 32);
        bool first = true;
        for (uintptr_t i = 0, count = std::min<uintptr_t>(il.arrayLength(dynamicArray), 2048); i < count; ++i) {
            auto* item = objects[i];
            if (!item) continue;
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, item));
            if (std::find(sampleNames.begin(), sampleNames.end(), std::wstring_view{name}) == sampleNames.end()) continue;
            const auto boneTransform = il.Invoke(getTransform, item);
            if (!first) json += ',';
            first = false;
            json += "{\"bone\":" + Text(name) + ",\"localPosition\":" + ReadVector<3>(il, getLocalPosition, boneTransform) +
                ",\"localRotation\":" + ReadVector<4>(il, getLocalRotation, boneTransform) +
                ",\"worldRotation\":" + ReadVector<4>(il, getWorldRotation, boneTransform) +
                ",\"worldPosition\":" + ReadVector<3>(il, getWorldPosition, boneTransform) +
                ",\"parameters\":" + ReadScalars(reflect, item,
                    {"damping", "stiffness", "spring", "mass", "wind", "useWindGlobalForce", "rootWeight"}) +
                ",\"ancestors\":[";
            auto* parent = boneTransform ? il.Invoke(getParent, boneTransform) : nullptr;
            for (size_t depth = 0; parent && depth < 6; ++depth) {
                if (depth) json += ',';
                const auto parentName = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, parent));
                json += "{\"name\":" + Text(parentName) +
                    ",\"localPosition\":" + ReadVector<3>(il, getLocalPosition, parent) +
                    ",\"localRotation\":" + ReadVector<4>(il, getLocalRotation, parent) +
                    ",\"worldPosition\":" + ReadVector<3>(il, getWorldPosition, parent) +
                    ",\"worldRotation\":" + ReadVector<4>(il, getWorldRotation, parent) + '}';
                if (parent == rootTransform) break;
                parent = il.Invoke(getParent, parent);
            }
            json += "]}";
        }
        il.gcFree(dynamicPin);
    }
    json += R"(],"authoredChainDrivers":[)";
    auto* transforms = children(findChildren, "UnityEngine", "Transform");
    auto* transformPin = transforms ? il.gcNew(transforms, true) : nullptr;
    if (transformPin) {
        constexpr std::array<std::wstring_view, 12> drivers{
            L"Move", L"Reference", L"Reference1_I", L"Reference2_I", L"Hips", L"Head", L"Head_Hair",
            L"Head1_I", L"Head1_E", L"Head2_I", L"Head2_E", L"LeftBackSideSkirt_A"
        };
        auto** items = reinterpret_cast<void**>(static_cast<char*>(transforms) + 32);
        bool first = true;
        for (uintptr_t i = 0, count = std::min<uintptr_t>(il.arrayLength(transforms), 2048); i < count; ++i) {
            auto* target = items[i];
            if (!target) continue;
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, target));
            if (std::find(drivers.begin(), drivers.end(), std::wstring_view{name}) == drivers.end()) continue;
            if (!first) json += ',';
            first = false;
            json += std::string(R"({"name":)") + Text(name) +
                R"(,"localPosition":)" + ReadVector<3>(il, getLocalPosition, target) +
                R"(,"localRotation":)" + ReadVector<4>(il, getLocalRotation, target) +
                R"(,"worldPosition":)" + ReadVector<3>(il, getWorldPosition, target) +
                R"(,"worldRotation":)" + ReadVector<4>(il, getWorldRotation, target) + '}';
        }
        il.gcFree(transformPin);
    }
    json += ']';
    if (skeleton) {
        includeInactive = true;
        auto* hierarchy = children(findChildren, "UnityEngine", "Transform");
        auto* pin = hierarchy ? il.gcNew(hierarchy, true) : nullptr;
        const auto count = pin ? il.arrayLength(hierarchy) : 0;
        const auto getParent = transform ? il.classGetMethod(transform, "get_parent", 0) : nullptr;
        const auto getLocalScale = transform ? il.classGetMethod(transform, "get_localScale", 0) : nullptr;
        const auto getId = objectClass ? il.classGetMethod(objectClass, "GetInstanceID", 0) : nullptr;
        const auto id = [&](void* node) {
            return node && getId ? std::to_string(il.ReadValue<int>(getId, node)) : std::string("null");
        };
        const auto pose = [&](void* node, const std::wstring& name) {
            return std::string(R"({"name":)") + Text(name) + R"(,"id":)" + id(node) +
                R"(,"parentId":)" + id(getParent ? il.Invoke(getParent, node) : nullptr) +
                R"(,"localPosition":)" + ReadVector<3>(il, getLocalPosition, node) +
                R"(,"localRotation":)" + ReadVector<4>(il, getLocalRotation, node) +
                R"(,"localScale":)" + ReadVector<3>(il, getLocalScale, node) +
                R"(,"worldPosition":)" + ReadVector<3>(il, getWorldPosition, node) +
                R"(,"worldRotation":)" + ReadVector<4>(il, getWorldRotation, node) +
                R"(,"worldScale":)" + ReadVector<3>(il, getWorldScale, node) + '}';
        };
        const auto offset = std::min<size_t>(skeleton->offset, count);
        const auto end = std::min<size_t>(offset + skeleton->limit, count);
        std::string page, targets;
        if (pin) {
            auto** items = reinterpret_cast<void**>(static_cast<char*>(hierarchy) + 32);
            for (size_t i = 0; i < count; ++i) {
                auto* node = items[i];
                if (!node) continue;
                const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, node));
                const bool target = name.starts_with(L"IKGoal_") || name.starts_with(L"FieldConstraint_") ||
                    name == L"LeftHand1_I" || name == L"RightHand1_I";
                const bool onPage = i >= offset && i < end;
                if (!target && !onPage) continue;
                const auto entry = pose(node, name);
                if (target) {
                    if (!targets.empty()) targets += ',';
                    targets += entry;
                }
                if (onPage) {
                    if (!page.empty()) page += ',';
                    page += entry;
                }
            }
            il.gcFree(pin);
        }
        json += R"(,"skeleton":{"transformCount":)" + (pin ? std::to_string(count) : "null") +
            R"(,"offset":)" + std::to_string(offset) + R"(,"nextOffset":)" +
            (skeleton->limit && end < count ? std::to_string(end) : "null") +
            R"(,"nodes":[)" + page + R"(],"ikAndConstraintNodes":[)" + targets + "]}";
        json += R"(,"humanoidArmBoneIds":{"leftShoulder":)" + id(bone(11)) +
            R"(,"rightShoulder":)" + id(bone(12)) + R"(,"leftUpperArm":)" + id(bone(13)) +
            R"(,"rightUpperArm":)" + id(bone(14)) + R"(,"leftLowerArm":)" + id(bone(15)) +
            R"(,"rightLowerArm":)" + id(bone(16)) + R"(,"leftHand":)" + id(bone(17)) +
            R"(,"rightHand":)" + id(bone(18)) + '}';
    }
    return json + '}';
}
}
