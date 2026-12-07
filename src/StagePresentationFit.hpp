#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class StagePresentationFit {
    using Vec2 = std::array<float, 2>;
    void *rect{}, *fitter{}, *alive{}, *destroy{}, *getRect{}, *setMode{}, *setRatio{};
    std::array<void*, 4> setGeometry{};
    std::array<Vec2, 4> originalGeometry{};
    int originalMode{};
    float originalRatio{};
    bool ownsFitter{}, active{};
    ULONGLONG retryAt{};
    const char* status = "off";

    bool Exists(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && il.ReadValue<bool>(alive, nullptr, false, args);
    }

    bool Bind(UnityIl2CppBridge& il, void* target, float aspect) {
        auto* object = il.FindClass("UnityEngine", "Object");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* transform = il.FindClass("UnityEngine", "RectTransform");
        auto* type = il.FindClass("UnityEngine.UI", "AspectRatioFitter");
        if (!object || !go || !transform || !type) return false;
        auto* get = il.FindMethodWithParams(go, "GetComponent", 1, "System.Type");
        auto* add = il.FindMethodWithParams(go, "AddComponent", 1, "System.Type");
        auto* getMode = il.classGetMethod(type, "get_aspectMode", 0);
        auto* getRatio = il.classGetMethod(type, "get_aspectRatio", 0);
        setMode = il.classGetMethod(type, "set_aspectMode", 1);
        setRatio = il.classGetMethod(type, "set_aspectRatio", 1);
        getRect = il.classGetMethod(transform, "get_rect", 0);
        alive = il.classGetMethod(object, "op_Implicit", 1);
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        if (!get || !add || !getMode || !getRatio || !setMode || !setRatio || !getRect || !alive || !destroy)
            return false;
        constexpr std::array getters{"get_anchorMin", "get_anchorMax", "get_sizeDelta", "get_anchoredPosition"};
        constexpr std::array setters{"set_anchorMin", "set_anchorMax", "set_sizeDelta", "set_anchoredPosition"};
        for (size_t index = 0; index < getters.size(); ++index) {
            auto* read = il.classGetMethod(transform, getters[index], 0);
            setGeometry[index] = il.classGetMethod(transform, setters[index], 1);
            if (!read || !setGeometry[index]) return false;
            const auto value = il.ReadValue<Vec2>(read, target, {NAN,NAN});
            if (!std::isfinite(value[0]) || !std::isfinite(value[1])) return false;
            originalGeometry[index] = value;
        }
        void* typeArg[]{il.typeGetObject(il.classGetType(type))};
        auto* owner = il.Invoke(il.mComponentGetGo, target);
        if (!owner || !typeArg[0]) return false;
        auto* component = il.Invoke(get, owner, typeArg);
        ownsFitter = !component;
        if (!ownsFitter) {
            originalMode = il.ReadValue<int>(getMode, component, -1);
            originalRatio = il.ReadValue<float>(getRatio, component, NAN);
            if (originalMode < 0 || originalMode > 4 || !std::isfinite(originalRatio)) return false;
        }
        rect = il.gcNew(target, false);
        if (!rect) return false;
        if (ownsFitter) component = il.Invoke(add, owner, typeArg);
        if (!component || !(fitter = il.gcNew(component, false))) {
            if (component && ownsFitter) {
                void* args[]{component};
                il.Invoke(destroy, nullptr, args);
            }
            return false;
        }
        int fitInParent = 3; // UnityEngine.UI.AspectRatioFitter.AspectMode.FitInParent
        void* modeArgs[]{&fitInParent}, *ratioArgs[]{&aspect};
        return il.InvokeSetter(setRatio, component, ratioArgs) && il.InvokeSetter(setMode, component, modeArgs);
    }

public:
    bool Active() const { return active; }
    const char* Status() const { return status; }

    void Update(UnityIl2CppBridge& il, void* target, bool wanted, float aspect) {
        if (rect && (!wanted || il.gcTarget(rect) != target || !Exists(il, target))) Clear(il);
        if (!wanted) { retryAt = 0; return; }
        if (!target) { status = "waiting_for_presentation_surface"; return; }
        if (!rect && GetTickCount64() < retryAt) return;
        if (!rect && !Bind(il, target, aspect)) {
            Clear(il);
            status = "presentation_fitter_unavailable";
            retryAt = GetTickCount64() + 500;
            return;
        }
        const auto size = il.ReadValue<std::array<float, 4>>(getRect, target);
        active = size[3] > 0.f && std::abs(size[2] / size[3] - aspect) < 0.015f;
        status = active ? "presentation_aspect_verified" : "waiting_for_presentation_layout";
    }

    void Clear(UnityIl2CppBridge& il) {
        auto* component = fitter ? il.gcTarget(fitter) : nullptr;
        if (Exists(il, component)) {
            int mode = ownsFitter ? 0 : originalMode;
            void* modeArgs[]{&mode};
            il.InvokeSetter(setMode, component, modeArgs);
            if (ownsFitter) {
                void* args[]{component};
                il.Invoke(destroy, nullptr, args);
            } else {
                void* ratioArgs[]{&originalRatio};
                il.InvokeSetter(setRatio, component, ratioArgs);
            }
        }
        auto* target = rect ? il.gcTarget(rect) : nullptr;
        if (Exists(il, target)) {
            for (size_t index = 0; index < setGeometry.size(); ++index) {
                void* args[]{originalGeometry[index].data()};
                il.InvokeSetter(setGeometry[index], target, args);
            }
        }
        if (fitter) il.gcFree(fitter);
        if (rect) il.gcFree(rect);
        fitter = rect = nullptr;
        active = ownsFitter = false;
        status = "off";
    }
};
}
