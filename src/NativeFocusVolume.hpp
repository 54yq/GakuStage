#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {

// Override only the focal plane of the imported scene's original DOF volumes.
// The timeline continues to own aperture, blur, blend weights and profile selection.
class NativeFocusVolume {
    using ReadField = void (*)(void*, void*, void*);
    using ObjectClass = void* (*)(void*);
    struct Parameter {
        void* handle;
        void* setValue;
        void* setOverride;
        float value;
        bool overridden;
    };
    std::vector<Parameter> leased;
    std::vector<void*> mutedComponents;
    void* activeField{};
    void (*writeField)(void*, void*, void*){};
    std::vector<void*> volumes;
    std::unordered_set<void*> discoveredVolumes;
    std::unordered_set<void*> controllerVolumes;
    void *getProfile{}, *sharedProfileField{}, *hasInstanceProfile{};
    void *controllerClass{}, *getControllerVolumes{}, *arrayItem{}, *unityVolumeClass{};
    int (*typeKind)(void*){};
    bool (*isAssignable)(void*, void*){};
    std::vector<void*> controllerVolumeFields;
    void *getEnabled{}, *weightField{}, *priorityField{};
    const char* status{"unresolved"};
    void* getComponents{};
    void* componentsField{};
    void* focalField{};
    void* dofClass{};
    ReadField readField{};
    ObjectClass objectClass{};
    void* DepthComponent(UnityIl2CppBridge& il, void* profile) {
        if (!profile) return nullptr;
        void* list = il.Invoke(getComponents, profile);
        if (!list && componentsField) readField(profile, componentsField, &list);
        if (!list) return nullptr;
        auto* klass = objectClass(list);
        auto* size = il.classGetMethod(klass, "get_Count", 0);
        auto* item = il.classGetMethod(klass, "get_Item", 1);
        const int count = std::clamp(il.ReadValue<int>(size, list), 0, 128);
        for (int i = 0; i < count; ++i) {
            void* args[]{&i};
            auto* component = il.Invoke(item, list, args);
            if (component && objectClass(component) == dofClass) return component;
        }
        return nullptr;
    }

    void* FocalParameter(UnityIl2CppBridge& il, void* profile) {
        void* parameter = nullptr;
        if (auto* component = DepthComponent(il, profile)) readField(component, focalField, &parameter);
        return parameter;
    }

    void* CurrentProfile(UnityIl2CppBridge& il, void* volume) {
        if (hasInstanceProfile && il.ReadBool(hasInstanceProfile, volume)) {
            if (auto* profile = il.Invoke(getProfile, volume)) return profile;
        }
        void* profile = nullptr;
        if (sharedProfileField) readField(volume, sharedProfileField, &profile);
        return profile;
    }

    uint32_t LayerBit(UnityIl2CppBridge& il, void* volume) {
        auto* owner = il.Invoke(il.mComponentGetGo, volume);
        const int layer = owner ? il.ReadValue<int>(il.mGoGetLayer, owner, -1) : -1;
        return layer >= 0 && layer < 32 ? 1u << layer : 0u;
    }

    bool SetParameter(UnityIl2CppBridge& il, void* parameter, float distance) {
        auto* klass = objectClass(parameter);
        auto* getValue = il.classGetMethod(klass, "get_value", 0);
        auto* getOverride = il.classGetMethod(klass, "get_overrideState", 0);
        auto* setValue = il.classGetMethod(klass, "set_value", 1);
        auto* setOverride = il.classGetMethod(klass, "set_overrideState", 1);
        if (!getValue || !getOverride || !setValue || !setOverride) return false;
        const float before = il.ReadValue<float>(getValue, parameter, NAN);
        if (!std::isfinite(before)) return false;
        if (std::none_of(leased.begin(), leased.end(), [&](const Parameter& entry) {
            return il.gcTarget(entry.handle) == parameter;
        })) {
            // Explicit focal overrides belong to the song, including transitions
            // where neighboring profiles get their distance from the camera target.
            if (il.ReadBool(getOverride, parameter)) return false;
            auto* saved = il.gcNew(parameter, false);
            if (!saved) return false;
            leased.push_back({saved, setValue, setOverride, before, il.ReadBool(getOverride, parameter)});
        }
        bool active = true;
        void* valueArgs[]{&distance};
        void* overrideArgs[]{&active};
        return il.InvokeSetter(setValue, parameter, valueArgs) &&
               il.InvokeSetter(setOverride, parameter, overrideArgs) &&
               il.ReadBool(getOverride, parameter) &&
               std::abs(il.ReadValue<float>(getValue, parameter, NAN) - distance) < 0.001f;
    }

public:
    bool Resolve(UnityIl2CppBridge& il, void* volumeClass) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        if (!module || !volumeClass) return false;
        const auto field = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        readField = reinterpret_cast<ReadField>(GetProcAddress(module, "il2cpp_field_get_value"));
        objectClass = reinterpret_cast<ObjectClass>(GetProcAddress(module, "il2cpp_object_get_class"));
        auto* profile = il.FindClass("UnityEngine.Rendering", "VolumeProfile");
        dofClass = il.FindClass("VL.Rendering", "VLDOF");
        if (!readField || !objectClass || !field || !profile || !dofClass) return false;
        controllerClass = il.FindClass("Campus.live", "CampusLiveVolumeController");
        unityVolumeClass = volumeClass;
        getControllerVolumes = controllerClass ? il.classGetMethod(controllerClass, "get_Volumes", 0) : nullptr;
        typeKind = reinterpret_cast<decltype(typeKind)>(GetProcAddress(module, "il2cpp_type_get_type"));
        isAssignable = reinterpret_cast<decltype(isAssignable)>(GetProcAddress(module, "il2cpp_class_is_assignable_from"));
        arrayItem = il.FindMethodWithParams(il.FindClass("System", "Array"), "GetValue", 1, "Int32");
        controllerVolumeFields.clear();
        const auto fields = reinterpret_cast<void*(*)(void*, void**)>(GetProcAddress(module, "il2cpp_class_get_fields"));
        const auto fieldType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_field_get_type"));
        const auto fromType = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_class_from_type"));
        const auto flags = reinterpret_cast<uint32_t(*)(void*)>(GetProcAddress(module, "il2cpp_field_get_flags"));
        if (controllerClass && fields && fieldType && fromType && flags) {
            void* cursor = nullptr;
            while (auto* member = fields(controllerClass, &cursor)) {
                constexpr uint32_t staticField = 0x10;
                if (!(flags(member) & staticField) && fromType(fieldType(member)) == volumeClass)
                    controllerVolumeFields.push_back(member);
            }
        }
        getProfile = il.classGetMethod(volumeClass, "get_profile", 0);
        sharedProfileField = field(volumeClass, "sharedProfile");
        hasInstanceProfile = il.classGetMethod(volumeClass, "HasInstantiatedProfile", 0);
        getEnabled = il.classGetMethod(volumeClass, "get_isActiveAndEnabled", 0);
        weightField = field(volumeClass, "weight");
        priorityField = field(volumeClass, "priority");
        getComponents = il.classGetMethod(profile, "get_components", 0);
        componentsField = field(profile, "components");
        focalField = field(dofClass, "focalPoint");
        auto* component = il.FindClass("UnityEngine.Rendering", "VolumeComponent");
        activeField = component ? field(component, "active") : nullptr;
        writeField = reinterpret_cast<decltype(writeField)>(GetProcAddress(module, "il2cpp_field_set_value"));
        return getProfile && sharedProfileField && (getComponents || componentsField) && focalField;
    }

    float AuthoredFocus(UnityIl2CppBridge& il, uint32_t mask) {
        if (!weightField || !priorityField) return NAN;
        float distance = NAN, order = -INFINITY;
        for (auto* handle : volumes) {
            auto* volume = il.gcTarget(handle);
            if (!volume || (getEnabled && !il.ReadBool(getEnabled, volume))) continue;
            float weight = 0.f, priority = 0.f;
            readField(volume, weightField, &weight);
            readField(volume, priorityField, &priority);
            if (!(weight > 0.f) || !std::isfinite(priority) || priority < order) continue;
            if (!(LayerBit(il, volume) & mask)) continue;
            auto* component = DepthComponent(il, CurrentProfile(il, volume));
            if (!component) continue;
            bool active = true;
            if (activeField) readField(component, activeField, &active);
            if (!active) continue;
            void* parameter = nullptr;
            readField(component, focalField, &parameter);
            if (!parameter) continue;
            auto* klass = objectClass(parameter);
            if (!il.ReadBool(il.classGetMethod(klass, "get_overrideState", 0), parameter)) continue;
            const float value = il.ReadValue<float>(il.classGetMethod(klass, "get_value", 0), parameter, NAN);
            if (!std::isfinite(value)) continue;
            distance = value;
            order = priority;
        }
        return distance;
    }

    void* ControllerClass() const { return controllerClass; }
    size_t ControllerVolumeCount() const { return controllerVolumes.size(); }

    void AddControllerVolumes(UnityIl2CppBridge& il, void* controller) {
        const auto remember = [&](void* volume) {
            if (!volume || !isAssignable || !isAssignable(unityVolumeClass, objectClass(volume))) return;
            if (discoveredVolumes.contains(volume) || Add(il, volume)) controllerVolumes.insert(volume);
        };
        for (auto* field : controllerVolumeFields) {
            void* volume = nullptr;
            readField(controller, field, &volume);
            if (volume && (discoveredVolumes.contains(volume) || Add(il, volume))) controllerVolumes.insert(volume);
        }
        auto* collection = il.Invoke(getControllerVolumes, controller);
        if (!collection || !typeKind) return;
        auto* klass = objectClass(collection);
        const bool array = typeKind(il.classGetType(klass)) == 0x1d;
        auto* item = array ? arrayItem : il.classGetMethod(klass, "get_Item", 1);
        const auto count = array ? il.arrayLength(collection) :
            static_cast<size_t>(std::max(0, il.ReadValue<int>(il.classGetMethod(klass, "get_Count", 0), collection, 0)));
        if (!item || count > 256) return;
        auto* collectionPin = il.gcNew(collection, false);
        if (!collectionPin) return;
        for (int i = 0; i < static_cast<int>(count); ++i) {
            void* args[]{&i};
            remember(il.Invoke(item, il.gcTarget(collectionPin), args));
        }
        il.gcFree(collectionPin);
    }

    bool Add(UnityIl2CppBridge& il, void* volume) {
        if (discoveredVolumes.contains(volume)) return false;
        auto* handle = il.gcNew(volume, false);
        if (!handle) return false;
        volumes.push_back(handle);
        discoveredVolumes.insert(volume);
        return true;
    }

    void Restore(UnityIl2CppBridge& il) {
        for (auto& entry : leased) {
            auto* parameter = il.gcTarget(entry.handle);
            void* valueArgs[]{&entry.value};
            void* overrideArgs[]{&entry.overridden};
            il.InvokeSetter(entry.setValue, parameter, valueArgs);
            il.InvokeSetter(entry.setOverride, parameter, overrideArgs);
            il.gcFree(entry.handle);
        }
        leased.clear();
    }

    bool SuppressStageDepth(UnityIl2CppBridge& il) {
        if (!activeField || !writeField) return false;
        bool found = false;
        for (auto* handle : volumes) {
            auto* volume = il.gcTarget(handle);
            if (!volume || (getEnabled && !il.ReadBool(getEnabled, volume))) continue;
            if (!DepthComponent(il, CurrentProfile(il, volume))) continue;
            auto* component = DepthComponent(il, il.Invoke(getProfile, volume));
            if (!component) continue;
            bool active = false;
            readField(component, activeField, &active);
            if (active) {
                if (std::none_of(mutedComponents.begin(), mutedComponents.end(), [&](void* saved) {
                    return il.gcTarget(saved) == component;
                })) {
                    auto* saved = il.gcNew(component, false);
                    if (!saved) continue;
                    mutedComponents.push_back(saved);
                }
                bool disabled = false;
                writeField(component, activeField, &disabled);
                readField(component, activeField, &active);
            }
            found |= !active;
        }
        return found;
    }

    void RestoreStageDepth(UnityIl2CppBridge& il) {
        for (auto* handle : mutedComponents) {
            if (auto* component = il.gcTarget(handle)) {
                bool active = true;
                writeField(component, activeField, &active);
            }
            il.gcFree(handle);
        }
        mutedComponents.clear();
    }

    void Clear(UnityIl2CppBridge& il) {
        RestoreStageDepth(il);
        Restore(il);
        for (auto* volume : volumes) il.gcFree(volume);
        volumes.clear();
        discoveredVolumes.clear();
        controllerVolumes.clear();
    }

    const char* Status() const { return status; }

    uint32_t DepthLayers(UnityIl2CppBridge& il) {
        uint32_t mask = 0;
        for (auto* handle : volumes) {
            auto* volume = il.gcTarget(handle);
            if (!volume || (getEnabled && !il.ReadBool(getEnabled, volume))) continue;
            const uint32_t layer = LayerBit(il, volume);
            if (!(layer & ~mask) || !FocalParameter(il, CurrentProfile(il, volume))) continue;
            mask |= layer;
        }
        return mask;
    }

    bool Apply(UnityIl2CppBridge& il, float distance, uint32_t mask) {
        Restore(il);
        bool confirmed = false, found = false;
        status = volumes.empty() ? "no_stage_volumes" : "no_stage_dof_parameter";
        for (auto* handle : volumes) {
            auto* volume = il.gcTarget(handle);
            if (!volume || (getEnabled && !il.ReadBool(getEnabled, volume))) continue;
            if (!(LayerBit(il, volume) & mask)) continue;
            if (weightField) {
                float weight = 0.f;
                readField(volume, weightField, &weight);
                if (!(weight > 0.f)) continue;
            }
            auto* component = DepthComponent(il, CurrentProfile(il, volume));
            if (!component) continue;
            if (activeField) {
                bool active = false;
                readField(component, activeField, &active);
                if (!active) continue;
            }
            void* parameter = nullptr;
            readField(component, focalField, &parameter);
            if (!parameter) continue;
            found = true;
            if (auto* writable = FocalParameter(il, il.Invoke(getProfile, volume)))
                confirmed |= SetParameter(il, writable, distance);
        }
        if (confirmed) status = "stage_volume";
        else if (found) status = "stage_volume_write_unconfirmed";
        return confirmed;
    }
};

}
