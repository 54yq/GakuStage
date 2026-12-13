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
        readActive = reinterpret_cast<decltype(readActive)>(
            resolve("UnityEngine.SceneManagement.SceneManager::GetActiveScene_Injected"));
        writeActive = reinterpret_cast<decltype(writeActive)>(
            resolve("UnityEngine.SceneManagement.SceneManager::SetActiveScene_Injected"));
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

    // Unity resolves RenderSettings (including the baked sky reflection)
    // from the active scene, independently of the camera and volume stack.
    void (*readActive)(int32_t*){};
    bool (*writeActive)(const int32_t*){};
    int32_t previousActive{}, activeVenue{};

    void RestoreEnvironment() {
        if (!previousActive) return;
        int32_t current{};
        readActive(&current);
        if (current == activeVenue) writeActive(&previousActive);
        previousActive = activeVenue = 0;
    }

    using RenderFn = void (*)(void*, void*, void*, void*);
    inline static RenderFn renderOriginal{};
    inline static std::atomic<NativeStageProbes*> renderOwner{};
    GakuHookService hooks{};
    void* renderAddress{};
    DWORD thread{};
    int32_t venue{}, backgroundScene{}, ownerScene{};
    uint64_t renders{};
    bool attemptedHook{}, detached{};

    // Keep game updates and all photography tools in the photography scene.
    // URP reads the active scene's ambient and specular environment before
    // rendering individual cameras, so a camera callback would be too late.
    static void Render(void* pipeline, void* context, void* cameras, void* method) {
        auto* self = renderOwner.load(std::memory_order_acquire);
        if (!self || GetCurrentThreadId() != self->thread || !self->venue || self->activeVenue) {
            renderOriginal(pipeline, context, cameras, method);
            return;
        }
        self->SelectEnvironment(self->venue, self->backgroundScene, self->ownerScene);
        struct Restore {
            NativeStageProbes* lighting;
            ~Restore() { lighting->RestoreEnvironment(); }
        } restore{self};
        if (self->activeVenue) ++self->renders;
        renderOriginal(pipeline, context, cameras, method);
    }

public:
    uint64_t VenueRenders() const { return renders; }
    void Configure(UnityIl2CppBridge& il, const GakuHostApi& host, int32_t scene, int32_t background, int32_t owner) {
        if (venue != scene) renders = 0;
        venue = scene;
        backgroundScene = background;
        ownerScene = owner;
        if (!scene || attemptedHook || !readActive || !writeActive) return;
        attemptedHook = true;
        auto* klass = il.FindClass("UnityEngine.Rendering.Universal", "UniversalRenderPipeline");
        auto* method = il.FindMethodWithParams(klass, "Render", 2, "ScriptableRenderContext", "List");
        auto* address = method ? *static_cast<void**>(method) : nullptr;
        if (!address || !host.queryService || host.queryService(host.hostContext, GAKU_SERVICE_HOOKS,
            1, sizeof(hooks), &hooks) != GAKU_OK || !hooks.acquire || !hooks.release) return;
        if (hooks.acquire(hooks.context, address, reinterpret_cast<void*>(&Render),
            reinterpret_cast<void**>(&renderOriginal)) != GAKU_OK) return;
        thread = GetCurrentThreadId();
        renderAddress = address;
        renderOwner.store(this, std::memory_order_release);
    }

    void SelectEnvironment(int32_t scene, int32_t background, int32_t owner) {
        if (activeVenue && activeVenue != scene) RestoreEnvironment();
        if (!scene || !background || !owner || activeVenue || !readActive || !writeActive) return;
        int32_t current{};
        readActive(&current);
        if (current != background && current != owner) return;
        if (writeActive(&scene)) {
            previousActive = current;
            activeVenue = scene;
        }
    }
    const char* Status() const { return status; }
    int Count() const { return count; }

    void Shutdown(UnityIl2CppBridge& il) {
        Clear(il);
        if (renderAddress) {
            renderOwner.store(nullptr, std::memory_order_release);
            hooks.release(hooks.context, renderAddress);
            renderAddress = nullptr;
        }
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
        venue = 0; renders = 0;
        RestoreEnvironment();
        const auto scene = std::exchange(attemptedScene, 0);
        if (!applied && !detached) return;
        detached = false;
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
        // Some external scenes have no baked data. In that case the
        // photography probes must not remain the global fallback.
        if (!original) {
            status = "scene_probes_unavailable";
            return;
        }
        if (native == original) native = nullptr;
        auto* retained = il.gcNew(photography, false);
        if (!retained) {
            status = "photography_probes_unavailable";
            return;
        }
        ReleasePhotographyProbes(il);
        photographyProbes = retained;
        if (native) {
            setProbes(native);
            tetrahedralize();
            count = getCount ? getCount() : -1;
        }
        if (!native || count == 0) {
            native = nullptr;
            auto* settings = il.FindClass("UnityEngine", "LightmapSettings");
            auto* setter = settings ? il.classGetMethod(settings, "set_lightProbes", 1) : nullptr;
            void* args[]{nullptr};
            if (setter) il.Invoke(setter, nullptr, args);
            count = 0;
        }
        restoreAfterUnload = 0;
        if (CurrentProbes(il) != native) {
            setProbes(original);
            tetrahedralize();
            status = "write_failed";
            count = getCount ? getCount() : -1;
            ReleasePhotographyProbes(il);
            return;
        }
        applied = native;
        photographyScene = originalScene;
        detached = !native;
        status = detached ? "isolated_without_probes" : "active";
    }
};

}
