#pragma once

#include "UnityStageRuntime.hpp"

namespace GakuStage {

class NativeStageProbes {
    void* (*getProbes)(){};
    void (*setProbes)(void*){};
    void* (*getSceneProbes)(const int32_t*){};
    void (*tetrahedralize)(){};
    int (*getCount)(){};
    void (*readField)(void*, void*, void*){};
    void *cachedPointerField{}, *getInstanceId{}, *photographyProbes{};
    void* applied{};
    int32_t photographyScene{}, attemptedScene{}, restoreAfterUnload{}, retiringScene{};
    int count{-1};
    const char* status{"inactive"};

    bool Resolve(UnityIl2CppBridge& il) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        const auto resolve = module ? reinterpret_cast<void*(*)(const char*)>(
            GetProcAddress(module, "il2cpp_resolve_icall")) : nullptr;
        const auto field = module ? reinterpret_cast<void*(*)(void*, const char*)>(
            GetProcAddress(module, "il2cpp_class_get_field_from_name")) : nullptr;
        readField = module ? reinterpret_cast<decltype(readField)>(
            GetProcAddress(module, "il2cpp_field_get_value")) : nullptr;
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!resolve || !field || !readField || !object) return false;
        cachedPointerField = field(object, "m_CachedPtr");
        getInstanceId = il.classGetMethod(object, "GetInstanceID", 0);
        getProbes = reinterpret_cast<decltype(getProbes)>(
            resolve("UnityEngine.LightmapSettings::get_lightProbes_Injected"));
        setProbes = reinterpret_cast<decltype(setProbes)>(
            resolve("UnityEngine.LightmapSettings::set_lightProbes_Injected"));
        getSceneProbes = reinterpret_cast<decltype(getSceneProbes)>(
            resolve("UnityEngine.LightProbes::GetSharedLightProbesForScene_Injected"));
        tetrahedralize = reinterpret_cast<decltype(tetrahedralize)>(
            resolve("UnityEngine.LightProbes::Tetrahedralize"));
        getCount = reinterpret_cast<decltype(getCount)>(resolve("UnityEngine.LightProbes::GetCount"));
        return getProbes && setProbes && getSceneProbes && tetrahedralize &&
            cachedPointerField && getInstanceId;
    }

    void* Unwrap(UnityIl2CppBridge& il, void* handle) const {
        if (!handle) return nullptr;
        auto* object = il.gcTarget(handle);
        if (!object || il.ReadValue<int>(getInstanceId, object) == 0) {
            il.gcFree(handle);
            return nullptr;
        }
        return object;
    }

    void* CachedPointer(void* object) const {
        void* pointer = nullptr;
        if (object) readField(object, cachedPointerField, &pointer);
        return pointer;
    }

    void* CurrentProbes(UnityIl2CppBridge& il) const {
        return CachedPointer(Unwrap(il, getProbes()));
    }

    void ReleasePhotographyProbes(UnityIl2CppBridge& il) {
        if (photographyProbes) il.gcFree(photographyProbes);
        photographyProbes = nullptr;
    }

public:
    const char* Status() const { return status; }
    int Count() const { return count; }

    void Shutdown(UnityIl2CppBridge& il) {
        Clear(il);
        ReleasePhotographyProbes(il);
        restoreAfterUnload = 0;
    }

    void FinishUnload(UnityIl2CppBridge& il, LiveBundleMountRunner& runner) {
        if (!restoreAfterUnload || runner.ContainsScene(il, retiringScene)) return;
        restoreAfterUnload = 0;
        if (auto* original = CachedPointer(il.gcTarget(photographyProbes))) {
            setProbes(original);
            tetrahedralize();
            count = getCount ? getCount() : -1;
            status = CurrentProbes(il) == original && count != 0 ? "restored" : "restore_failed";
        } else {
            status = "photography_probes_unavailable";
        }
        ReleasePhotographyProbes(il);
    }

    void Clear(UnityIl2CppBridge& il) {
        const auto scene = std::exchange(attemptedScene, 0);
        if (!applied) return;
        if (CurrentProbes(il) == applied) {
            if (auto* original = CachedPointer(il.gcTarget(photographyProbes))) {
                setProbes(original);
                tetrahedralize();
                count = getCount ? getCount() : -1;
                status = CurrentProbes(il) == original ? "restored" : "restore_failed";
                restoreAfterUnload = photographyScene;
                retiringScene = scene;
            } else {
                status = "photography_probes_unavailable";
            }
        } else {
            status = "released";
        }
        if (!restoreAfterUnload) ReleasePhotographyProbes(il);
        applied = nullptr;
        photographyScene = 0;
    }

    void Apply(UnityIl2CppBridge& il, int32_t scene, int32_t originalScene) {
        if (!scene || !originalScene || scene == originalScene) {
            Clear(il);
            return;
        }
        if (attemptedScene == scene) return;
        Clear(il);
        attemptedScene = scene;
        if (!Resolve(il)) {
            status = "binding_unavailable";
            return;
        }
        auto* native = CachedPointer(Unwrap(il, getSceneProbes(&scene)));
        auto* photography = restoreAfterUnload == originalScene && photographyProbes ?
            il.gcTarget(photographyProbes) : Unwrap(il, getSceneProbes(&originalScene));
        auto* original = CachedPointer(photography);
        if (!native || !original || native == original) {
            status = "scene_probes_unavailable";
            return;
        }
        auto* retained = il.gcNew(photography, false);
        if (!retained) {
            status = "photography_probes_unavailable";
            return;
        }
        ReleasePhotographyProbes(il);
        photographyProbes = retained;
        setProbes(native);
        tetrahedralize();
        restoreAfterUnload = 0;
        count = getCount ? getCount() : -1;
        if (CurrentProbes(il) != native) {
            setProbes(original);
            tetrahedralize();
            status = "write_failed";
            ReleasePhotographyProbes(il);
            return;
        }
        applied = native;
        photographyScene = originalScene;
        status = "active";
    }
};

}
