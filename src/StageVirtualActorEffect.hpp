#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {

class StageVirtualActorEffect {
    struct RendererLease {
        void* renderer;
        void* materials;
        uint32_t mask;
    };
    std::vector<RendererLease> leases;
    std::unordered_map<void*, void*> materialCopies;
    void* appliedRoot{};
    void* shaderHandle{};
    const char* status = "idle";
    void *setMaterials{}, *setMask{}, *destroy{};

    static void* LoadShader(UnityIl2CppBridge& il, void* bundle, void* shaderClass) {
        if (!bundle || LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, bundle)) != L"actor-shader")
            return nullptr;
        auto* load = il.FindMethodWithParams(il.cAssetBundle, "LoadAllAssets", 1, "System.Type");
        void* args[]{il.typeGetObject(il.classGetType(shaderClass))};
        auto* shaders = load && args[0] ? il.Invoke(load, bundle, args) : nullptr;
        auto* pin = shaders ? il.gcNew(shaders, true) : nullptr;
        if (!pin) return nullptr;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(shaders) + 32);
        void* shader{};
        for (uintptr_t i = 0; !shader && i < il.arrayLength(shaders); ++i) {
            if (items[i] && LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, items[i])) ==
                L"Campus/Actor/VirtualEffect") shader = items[i];
        }
        il.gcFree(pin);
        return shader;
    }

    static void* FindShader(UnityIl2CppBridge& il, void* shaderClass, void* findShader) {
        void* findArgs[]{il.stringNew("Campus/Actor/VirtualEffect")};
        if (auto* shader = il.Invoke(findShader, nullptr, findArgs)) return shader;
        if (!il.cAssetBundle || !il.mFindResources) return nullptr;
        void* args[]{il.typeGetObject(il.classGetType(il.cAssetBundle))};
        auto* bundles = args[0] ? il.Invoke(il.mFindResources, nullptr, args) : nullptr;
        auto* pin = bundles ? il.gcNew(bundles, true) : nullptr;
        if (!pin) return nullptr;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(bundles) + 32);
        void* shader{};
        for (uintptr_t i = 0; !shader && i < il.arrayLength(bundles); ++i)
            shader = LoadShader(il, items[i], shaderClass);
        il.gcFree(pin);
        return shader;
    }

public:
    const char* Status() const { return status; }
    void BindShader(UnityIl2CppBridge& il, const std::vector<void*>& bundles) {
        if (shaderHandle) il.gcFree(std::exchange(shaderHandle, nullptr));
        auto* shaderClass = il.FindClass("UnityEngine", "Shader");
        if (!shaderClass || !il.cAssetBundle) return;
        for (auto* handle : bundles) {
            if (auto* shader = LoadShader(il, il.gcTarget(handle), shaderClass)) {
                shaderHandle = il.gcNew(shader, false);
                break;
            }
        }
    }
    void Clear(UnityIl2CppBridge& il) {
        Restore(il);
        if (shaderHandle) il.gcFree(std::exchange(shaderHandle, nullptr));
        status = "idle";
    }
    void Restore(UnityIl2CppBridge& il) {
        for (const auto& lease : leases) {
            if (auto* renderer = il.gcTarget(lease.renderer)) {
                void* materials[]{il.gcTarget(lease.materials)};
                auto mask = lease.mask;
                void* flags[]{&mask};
                il.InvokeSetter(setMaterials, renderer, materials);
                il.InvokeSetter(setMask, renderer, flags);
            }
            il.gcFree(lease.materials);
            il.gcFree(lease.renderer);
        }
        leases.clear();
        for (const auto& [source, copy] : materialCopies) {
            void* args[]{il.gcTarget(copy)};
            if (args[0]) il.InvokeSetter(destroy, nullptr, args);
            il.gcFree(copy);
        }
        materialCopies.clear();
        if (appliedRoot) il.gcFree(std::exchange(appliedRoot, nullptr));
    }

    void Apply(UnityIl2CppBridge& il, void* root) {
        if (appliedRoot && il.gcTarget(appliedRoot) == root) return;
        Restore(il);
        status = "no_actor";
        if (!root || !il.arrayNew || !il.cRenderer) return;
        status = "renderer_api";

        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* gameObject = il.Invoke(il.mComponentGetGo, root);
        auto* shader = il.FindClass("UnityEngine", "Shader");
        auto* material = il.FindClass("UnityEngine", "Material");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!go || !gameObject || !shader || !material || !object) return;
        auto* findShader = il.classGetMethod(shader, "Find", 1);
        auto* children = il.FindMethodWithParams(go, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        auto* instantiate = il.FindMethodWithParams(object, "Instantiate", 1, "UnityEngine.Object");
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        auto* getMaterials = il.classGetMethod(il.cRenderer, "get_sharedMaterials", 0);
        setMaterials = il.classGetMethod(il.cRenderer, "set_sharedMaterials", 1);
        auto* getMask = il.classGetMethod(il.cRenderer, "get_renderingLayerMask", 0);
        setMask = il.classGetMethod(il.cRenderer, "set_renderingLayerMask", 1);
        auto* getShader = il.classGetMethod(material, "get_shader", 0);
        auto* setShader = il.classGetMethod(material, "set_shader", 1);
        auto* getQueue = il.classGetMethod(material, "get_renderQueue", 0);
        auto* setQueue = il.classGetMethod(material, "set_renderQueue", 1);
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        const auto writeReference = module ? reinterpret_cast<void(*)(void*, void**, void*)>(
            GetProcAddress(module, "il2cpp_gc_wbarrier_set_field")) : nullptr;
        if (!writeReference) { status = "array_write_barrier"; return; }
        const std::pair<const char*, void*> methods[]{
            {"shader_find", findShader}, {"actor_renderers", children}, {"material_clone", instantiate},
            {"material_destroy", destroy}, {"get_materials", getMaterials}, {"set_materials", setMaterials},
            {"get_render_mask", getMask}, {"set_render_mask", setMask}, {"get_shader", getShader},
            {"set_shader", setShader}, {"get_queue", getQueue}, {"set_queue", setQueue},
        };
        for (const auto& [name, method] : methods) {
            if (method) continue;
            status = name;
            return;
        }
        auto* effectShader = shaderHandle ? il.gcTarget(shaderHandle) : FindShader(il, shader, findShader);
        status = "virtual_shader_unavailable";
        if (!effectShader) return;
        status = "no_actor_materials";
        bool includeInactive = true;
        void* childArgs[]{il.typeGetObject(il.classGetType(il.cRenderer)), &includeInactive};
        auto* renderers = childArgs[0] ? il.Invoke(children, gameObject, childArgs) : nullptr;
        auto* rendererPin = renderers ? il.gcNew(renderers, true) : nullptr;
        if (!rendererPin) return;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(renderers) + 32);
        for (uintptr_t i = 0; i < il.arrayLength(renderers); ++i) {
            auto* renderer = items[i];
            if (!renderer) continue;
            const auto mask = il.ReadValue<uint32_t>(getMask, renderer, 0);
            // The native pass uses the existing body/face/hair partition with the virtual actor flags.
            constexpr uint32_t partMask = 0x7000;
            const auto part = mask & partMask;
            if (!part) continue;
            auto* original = il.Invoke(getMaterials, renderer);
            auto* originalPin = original ? il.gcNew(original, true) : nullptr;
            if (!originalPin) continue;
            const auto count = il.arrayLength(original);
            auto* replacement = count ? il.arrayNew(material, count) : nullptr;
            auto* replacementPin = replacement ? il.gcNew(replacement, true) : nullptr;
            bool changed = false;
            bool valid = replacementPin != nullptr;
            auto** materials = reinterpret_cast<void**>(static_cast<char*>(original) + 32);
            auto** changedMaterials = valid ? reinterpret_cast<void**>(static_cast<char*>(replacement) + 32) : nullptr;
            for (int j = 0; valid && j < static_cast<int>(count); ++j) {
                auto* source = materials[j];
                auto* selected = source;
                auto* sourceShader = source ? il.Invoke(getShader, source) : nullptr;
                const auto name = sourceShader ?
                    LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, sourceShader)) : std::wstring{};
                if (name.starts_with(L"Campus/Actor/")) {
                    if (sourceShader != effectShader) {
                        auto copy = materialCopies.find(source);
                        if (copy == materialCopies.end()) {
                            void* copyArgs[]{source};
                            auto* clone = il.Invoke(instantiate, nullptr, copyArgs);
                            auto* cloneHandle = clone ? il.gcNew(clone, false) : nullptr;
                            if (!cloneHandle) { valid = false; break; }
                            copy = materialCopies.emplace(source, cloneHandle).first;
                            auto queue = il.ReadValue<int>(getQueue, source, -1);
                            void* queueArgs[]{&queue};
                            if (!il.InvokeSetter(setShader, clone, &effectShader) ||
                                !il.InvokeSetter(setQueue, clone, queueArgs)) { valid = false; break; }
                        }
                        selected = il.gcTarget(copy->second);
                    }
                    changed = true;
                }
                writeReference(replacement, &changedMaterials[j], selected);
            }
            if (valid && changed) {
                auto* rendererHandle = il.gcNew(renderer, false);
                if (rendererHandle) {
                    leases.push_back({rendererHandle, originalPin, mask});
                    originalPin = nullptr;
                    auto effectMask = part | 0x800f24u;
                    void* materialsArgs[]{replacement};
                    void* maskArgs[]{&effectMask};
                    if (!il.InvokeSetter(setMaterials, renderer, materialsArgs) ||
                        !il.InvokeSetter(setMask, renderer, maskArgs)) {
                        if (replacementPin) il.gcFree(replacementPin);
                        il.gcFree(rendererPin);
                        Restore(il);
                        status = "renderer_write_failed";
                        return;
                    }
                }
            }
            if (replacementPin) il.gcFree(replacementPin);
            if (originalPin) il.gcFree(originalPin);
        }
        il.gcFree(rendererPin);
        if (!leases.empty()) appliedRoot = il.gcNew(root, false);
        if (appliedRoot) status = "virtual_material_applied";
        else Restore(il);
    }
};

}  // namespace GakuStage
