#pragma once
#include "PhotographyLighting.hpp"

namespace GakuStage {
// The imported Light director selects and blends these profiles. Disable only fog
// overrides in its current profiles, preserving the rest of the volume stack.
class NativeStageFog {
    struct Lease { void* handle; bool authoredActive; };
    std::vector<void*> volumes;
    std::vector<Lease> leases;
    std::vector<void*> currentFog;
    std::array<int, 2> scenes{};
    void *volumeClass{}, *depthFog{}, *sphereFog{}, *profileRef{}, *components{}, *active{}, *alive{};
    void* (*objectClass)(void*){};
    void (*readField)(void*, void*, void*){};
    void (*writeField)(void*, void*, void*){};
    ULONGLONG nextScan{};
    bool supported{};
    unsigned suppressed{};

    void Restore(UnityIl2CppBridge& il, Lease& item) {
        if (auto* value = il.gcTarget(item.handle))
            writeField(value, active, &item.authoredActive);
        il.gcFree(item.handle);
    }

public:
    bool Available() const { return supported; }
    size_t CurrentCount() const { return currentFog.size(); }
    unsigned SuppressedCount() const { return suppressed; }

    void Reset(UnityIl2CppBridge& il) {
        for (auto& item : leases) Restore(il, item);
        for (auto* handle : volumes) il.gcFree(handle);
        leases.clear();
        volumes.clear();
        currentFog.clear();
        scenes = {};
        supported = false;
        nextScan = 0;
        suppressed = 0;
    }

    void Bind(UnityIl2CppBridge& il, int scene, int environment, bool authored) {
        Reset(il);
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        if (!module) return;
        const auto field = reinterpret_cast<void*(*)(void*, const char*)>(
            GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        objectClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_get_class"));
        readField = reinterpret_cast<void(*)(void*, void*, void*)>(GetProcAddress(module, "il2cpp_field_get_value"));
        writeField = reinterpret_cast<void(*)(void*, void*, void*)>(GetProcAddress(module, "il2cpp_field_set_value"));
        volumeClass = il.FindClass("UnityEngine.Rendering", "Volume");
        auto* profileClass = il.FindClass("UnityEngine.Rendering", "VolumeProfile");
        auto* component = il.FindClass("UnityEngine.Rendering", "VolumeComponent");
        auto* object = il.FindClass("UnityEngine", "Object");
        depthFog = il.FindClass("VL.Rendering", "DepthFog");
        sphereFog = il.FindClass("VL.Rendering", "SphereFog");
        if (!field || !objectClass || !readField || !writeField || !volumeClass || !profileClass ||
            !component || !object || (!depthFog && !sphereFog)) return;
        profileRef = il.classGetMethod(volumeClass, "get_profileRef", 0);
        alive = il.classGetMethod(object, "op_Implicit", 1);
        components = field(profileClass, "components");
        active = field(component, "active");
        if (!profileRef || !alive || !components || !active) return;
        scenes = {scene, scene == environment ? 0 : environment};
        supported = authored;
    }

    void Apply(UnityIl2CppBridge& il, bool enabled) {
        if (!scenes[0]) return;
        const auto now = GetTickCount64();
        // With authored fog enabled, only the status counter needs discovery.
        // Never throttle suppression, or the first frame that restores it.
        if (enabled && leases.empty() && now < nextScan) return;
        if (now >= nextScan) {
            for (auto* handle : volumes) il.gcFree(handle);
            volumes.clear();
            PhotographyLighting::VisitSceneComponents(il, volumeClass, scenes[0], [&](void* volume, void*) {
                if (auto* handle = il.gcNew(volume, false)) volumes.push_back(handle);
            }, scenes[1]);
            nextScan = now + 500;
        }
        currentFog.clear();
        suppressed = 0;
        std::vector<void*> profiles;
        for (auto* handle : volumes) {
            auto* volume = il.gcTarget(handle);
            void* aliveArgs[]{volume};
            if (!volume || !il.ReadValue<bool>(alive, nullptr, false, aliveArgs)) continue;
            auto* profile = il.Invoke(profileRef, volume);
            if (!profile || std::find(profiles.begin(), profiles.end(), profile) != profiles.end()) continue;
            profiles.push_back(profile);
            void* list = nullptr;
            readField(profile, components, &list);
            if (!list) continue;
            auto* klass = objectClass(list);
            auto* getCount = il.classGetMethod(klass, "get_Count", 0);
            auto* getItem = il.classGetMethod(klass, "get_Item", 1);
            const int count = std::clamp(il.ReadValue<int>(getCount, list), 0, 128);
            for (int i = 0; i < count; ++i) {
                void* args[]{&i};
                auto* fog = il.Invoke(getItem, list, args);
                auto* type = fog ? objectClass(fog) : nullptr;
                if (!type || (type != depthFog && type != sphereFog) ||
                    std::find(currentFog.begin(), currentFog.end(), fog) != currentFog.end()) continue;
                currentFog.push_back(fog);
            }
        }
        supported |= !currentFog.empty();

        for (auto it = leases.begin(); it != leases.end();) {
            if (enabled || std::find(currentFog.begin(), currentFog.end(), il.gcTarget(it->handle)) == currentFog.end()) {
                Restore(il, *it);
                it = leases.erase(it);
            } else ++it;
        }
        if (enabled) return;
        for (auto* fog : currentFog) {
            bool authoredActive = false;
            readField(fog, active, &authoredActive);
            auto it = std::find_if(leases.begin(), leases.end(),
                [&](const Lease& lease) { return il.gcTarget(lease.handle) == fog; });
            if (it == leases.end()) {
                if (!authoredActive) continue;
                auto* handle = il.gcNew(fog, false);
                if (!handle) continue;
                leases.push_back({handle, authoredActive});
            }
            if (authoredActive) {
                bool disabled = false;
                writeField(fog, active, &disabled);
            }
            bool readback = true;
            readField(fog, active, &readback);
            if (!readback) ++suppressed;
        }
    }
};
}
