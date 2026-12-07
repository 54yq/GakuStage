#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {

class StageCasterAudit {
    struct Entry { void* handle; int original; };
    std::vector<Entry> overrides;
    void* setMode{};
public:
    unsigned renderers{}, enabledCasters{};
    uint32_t layers{};

    void Restore(UnityIl2CppBridge& il) {
        for (auto& entry : overrides) {
            void* args[]{&entry.original};
            il.InvokeSetter(setMode, il.gcTarget(entry.handle), args);
            il.gcFree(entry.handle);
        }
        overrides.clear();
        renderers = enabledCasters = layers = 0;
    }

    void Sample(UnityIl2CppBridge& il, const std::vector<void*>& owners, bool repair) {
        Restore(il);
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        if (!goClass || !il.cRenderer || owners.empty()) return;
        auto* getRenderers = il.FindMethodWithParams(goClass, "GetComponentsInChildren", 2, "System.Type", "Boolean");
        auto* getMode = il.classGetMethod(il.cRenderer, "get_shadowCastingMode", 0);
        setMode = il.classGetMethod(il.cRenderer, "set_shadowCastingMode", 1);
        auto* rendererType = il.typeGetObject(il.classGetType(il.cRenderer));
        if (!getRenderers || !getMode || !setMode || !rendererType) return;
        bool inactive = false;
        void* findArgs[]{rendererType, &inactive};
        for (auto* owner : owners) {
            auto* array = il.Invoke(getRenderers, owner, findArgs);
            auto* pin = array ? il.gcNew(array, true) : nullptr;
            if (!pin) continue;
            unsigned existing = 0;
            std::vector<void*> off;
            auto** entries = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
            for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
                auto* renderer = entries[i];
                if (!renderer || !il.ReadBool(il.mRendererGetEnabled, renderer)) continue;
                auto* go = il.Invoke(il.mComponentGetGo, renderer);
                if (!go) continue;
                const int layer = il.ReadValue<int>(il.mGoGetLayer, go, -1);
                if (layer >= 0 && layer < 32) layers |= 1u << layer;
                ++renderers;
                const int mode = il.ReadValue<int>(getMode, renderer, -1);
                if (mode > 0) ++existing;
                else if (mode == 0) off.push_back(renderer);
            }
            enabledCasters += existing;
            // Preserve authorship for costumes that already supply an enabled caster.
            if (repair && !existing) {
                for (auto* renderer : off) {
                    auto* handle = il.gcNew(renderer, false);
                    if (!handle) continue;
                    int on = 1;
                    void* args[]{&on};
                    if (il.InvokeSetter(setMode, renderer, args)) {
                        overrides.push_back({handle, 0});
                        enabledCasters += il.ReadValue<int>(getMode, renderer, 0) == on;
                    } else il.gcFree(handle);
                }
            }
            il.gcFree(pin);
        }
    }
};

}
