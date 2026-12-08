#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class NativeTitanOverlay {
    void *handle{}, *setCamera{}, *getCamera{}, *setEnabled{}, *getMode{}, *setMode{};
    bool visible{};

public:
    void Bind(UnityIl2CppBridge& il, void* canvas, void* klass) {
        Clear(il);
        getMode = il.classGetMethod(klass, "get_renderMode", 0);
        setMode = il.classGetMethod(klass, "set_renderMode", 1);
        setCamera = il.classGetMethod(klass, "set_worldCamera", 1);
        getCamera = il.classGetMethod(klass, "get_worldCamera", 0);
        setEnabled = il.classGetMethod(klass, "set_enabled", 1);
        if (setCamera && getCamera && setEnabled && getMode && setMode) handle = il.gcNew(canvas, false);
    }

    void Apply(UnityIl2CppBridge& il, void* camera) {
        auto* canvas = handle ? il.gcTarget(handle) : nullptr;
        if (!canvas) return;
        if (il.Invoke(getCamera, canvas) != camera) {
            void* args[]{camera};
            if (!il.InvokeSetter(setCamera, canvas, args) || il.Invoke(getCamera, canvas) != camera)
                camera = nullptr;
        }
        if (camera && il.ReadValue<int>(getMode, canvas, -1) != 1) {
            int screenSpaceCamera = 1;
            void* args[]{&screenSpaceCamera};
            if (!il.InvokeSetter(setMode, canvas, args) ||
                il.ReadValue<int>(getMode, canvas, -1) != screenSpaceCamera) camera = nullptr;
        }
        const bool wanted = camera != nullptr;
        if (wanted != visible) {
            bool enabled = wanted;
            void* args[]{&enabled};
            if (il.InvokeSetter(setEnabled, canvas, args)) visible = wanted;
        }
    }

    void Clear(UnityIl2CppBridge& il) {
        if (handle) {
            Apply(il, nullptr);
            il.gcFree(handle);
        }
        handle = nullptr;
        visible = false;
    }

    bool Active() const { return visible; }
};
}
