#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class StageLetterbox {
    void *root{}, *controlsHandle{}, *parentHandle{}, *destroy{}, *setActive{}, *objectAlive{};
    void *setAnchorMin{}, *setAnchorMax{}, *getParent{}, *getSiblingIndex{}, *setSiblingIndex{};
    void* frameTransform{};
    std::array<void*, 2> rectangles{};
    bool enabled{}, attempted{};
    const char* status = "off";
    float appliedHeight{-1.f};

    bool Exists(UnityIl2CppBridge& il, void* object) const {
        void* args[]{object};
        return object && il.ReadValue<bool>(objectAlive, nullptr, false, args);
    }

    bool Create(UnityIl2CppBridge& il, void* controls, void* uiRoot) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        status = "missing_ui_types";
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* rect = il.FindClass("UnityEngine", "RectTransform");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* image = il.FindClass("UnityEngine.UI", "Image");
        auto* graphic = il.FindClass("UnityEngine.UI", "Graphic");
        auto* layout = il.FindClass("UnityEngine.UI", "LayoutElement");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!module || !go || !rect || !transform || !image || !graphic || !object) return false;
        status = "missing_ui_methods";
        auto allocate = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_new"));
        auto* ctor = il.FindMethodWithParams(go, ".ctor", 1, "String");
        auto* addComponent = il.FindMethodWithParams(go, "AddComponent", 1, "System.Type");
        auto* getTransform = il.classGetMethod(go, "get_transform", 0);
        auto* setParent = il.FindMethodWithParams(transform, "SetParent", 2, "Transform", "Boolean");
        getSiblingIndex = il.classGetMethod(transform, "GetSiblingIndex", 0);
        setSiblingIndex = il.classGetMethod(transform, "SetSiblingIndex", 1);
        objectAlive = il.classGetMethod(object, "op_Implicit", 1);
        auto* setColor = il.classGetMethod(graphic, "set_color", 1);
        auto* raycast = il.classGetMethod(graphic, "set_raycastTarget", 1);
        auto* offsetMin = il.classGetMethod(rect, "set_offsetMin", 1);
        auto* offsetMax = il.classGetMethod(rect, "set_offsetMax", 1);
        setAnchorMin = il.classGetMethod(rect, "set_anchorMin", 1);
        setAnchorMax = il.classGetMethod(rect, "set_anchorMax", 1);
        setActive = il.classGetMethod(go, "SetActive", 1);
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        if (!allocate || !ctor || !addComponent || !getTransform || !setParent ||
            !getSiblingIndex || !setSiblingIndex || !objectAlive || !setColor || !raycast || !offsetMin || !offsetMax ||
            !setAnchorMin || !setAnchorMax || !setActive || !destroy) return false;
        auto* rectType = il.typeGetObject(il.classGetType(rect));
        auto* imageType = il.typeGetObject(il.classGetType(image));
        if (!rectType || !imageType || !Exists(il, uiRoot)) return false;
        const auto create = [&](const char* label) -> void* {
            auto* item = allocate(go);
            void* args[]{il.stringNew(label)};
            return item && args[0] && il.InvokeSetter(ctor, item, args) ? item : nullptr;
        };
        status = "photography_ui_attach_failed";
        auto* owner = create("GakuStage Letterbox");
        if (!owner) return false;
        root = il.gcNew(owner, false);
        if (!root) {
            void* args[]{owner};
            il.Invoke(destroy, nullptr, args);
            return false;
        }
        bool off = false;
        void* disabled[]{&off}, *rectArgs[]{rectType}, *parentArgs[]{uiRoot, &off};
        auto* parent = il.Invoke(addComponent, owner, rectArgs);
        if (!parent) {
            // UI Image installs its required RectTransform on Unity builds that
            // reject adding RectTransform directly to a plain GameObject.
            void* imageArgs[]{imageType};
            auto* placeholder = il.Invoke(addComponent, owner, imageArgs);
            auto* behaviour = il.FindClass("UnityEngine", "Behaviour");
            auto* setEnabled = behaviour ? il.classGetMethod(behaviour, "set_enabled", 1) : nullptr;
            if (!placeholder || !il.InvokeSetter(raycast, placeholder, disabled) ||
                !il.InvokeSetter(setEnabled, placeholder, disabled)) return false;
            parent = il.Invoke(getTransform, owner);
        }
        if (layout) {
            auto* ignoreLayout = il.classGetMethod(layout, "set_ignoreLayout", 1);
            auto* layoutType = il.typeGetObject(il.classGetType(layout));
            if (ignoreLayout && layoutType) {
                void* args[]{layoutType};
                auto* element = il.Invoke(addComponent, owner, args);
                bool ignore = true;
                void* value[]{&ignore};
                if (!il.InvokeSetter(ignoreLayout, element, value)) return false;
            }
        }
        std::array<float, 2> zero{}, one{1.f, 1.f};
        void* zeroArgs[]{zero.data()}, *oneArgs[]{one.data()};
        if (!parent || !il.InvokeSetter(setActive, owner, disabled) ||
            !il.InvokeSetter(setParent, parent, parentArgs) ||
            !il.InvokeSetter(setAnchorMin, parent, zeroArgs) || !il.InvokeSetter(setAnchorMax, parent, oneArgs) ||
            !il.InvokeSetter(offsetMin, parent, zeroArgs) || !il.InvokeSetter(offsetMax, parent, zeroArgs)) return false;
        // The bars are a sibling of the controls group, outside its visibility state.
        auto* uiObject = il.Invoke(il.mComponentGetGo, uiRoot);
        int uiLayer = uiObject ? il.ReadValue<int>(il.mGoGetLayer, uiObject, 5) : 5;
        void* layerArgs[]{&uiLayer};
        if (!il.InvokeSetter(il.mGoSetLayer, owner, layerArgs)) return false;
        parentHandle = il.gcNew(uiRoot, false);
        controlsHandle = il.gcNew(controls, false);
        frameTransform = il.gcNew(parent, false);
        if (!parentHandle || !controlsHandle || !frameTransform) return false;
        status = "bar_creation_failed";
        for (size_t i = 0; i < rectangles.size(); ++i) {
            auto* bar = create(i ? "Top" : "Bottom");
            if (!bar) return false;
            void* imageArgs[]{imageType};
            auto* imageComponent = il.Invoke(addComponent, bar, imageArgs);
            auto* barRect = imageComponent ? il.Invoke(getTransform, bar) : nullptr;
            void* parentArgs[]{parent, &off};
            if (!barRect || !il.InvokeSetter(setParent, barRect, parentArgs)) {
                void* args[]{bar};
                il.Invoke(destroy, nullptr, args);
                return false;
            }
            std::array<float, 4> black{0.f, 0.f, 0.f, 1.f};
            std::array<float, 2> zero{};
            void* color[]{black.data()}, *offset[]{zero.data()};
            if (!imageComponent || !il.InvokeSetter(il.mGoSetLayer, bar, layerArgs) ||
                !il.InvokeSetter(setColor, imageComponent, color) || !il.InvokeSetter(raycast, imageComponent, disabled) ||
                !il.InvokeSetter(offsetMin, barRect, offset) || !il.InvokeSetter(offsetMax, barRect, offset)) return false;
            rectangles[i] = il.gcNew(barRect, false);
            if (!rectangles[i]) return false;
        }
        return true;
    }

public:
    bool Active() const { return enabled; }
    const char* Status() const { return status; }

    void Update(UnityIl2CppBridge& il, void* controls, bool wanted, float barHeight) {
        if (controls && !getParent) {
            auto* transform = il.FindClass("UnityEngine", "Transform");
            if (transform) getParent = il.classGetMethod(transform, "get_parent", 0);
        }
        auto* uiRoot = controls && getParent ? il.Invoke(getParent, controls) : nullptr;
        if (root && (!Exists(il, il.gcTarget(root)) || il.gcTarget(controlsHandle) != controls ||
            il.gcTarget(parentHandle) != uiRoot)) Clear(il);
        if (!wanted) attempted = false;
        if (wanted && barHeight > 0.f && !uiRoot) {
            status = "waiting_for_presentation_ui";
            return;
        }
        if (wanted && barHeight > 0.f && !root && !attempted) {
            attempted = true;
            if (!Create(il, controls, uiRoot)) {
                const auto* error = status;
                Clear(il);
                status = error;
                attempted = true;
            }
        }
        if (!root) {
            if (!wanted) status = "off";
            else if (barHeight <= 0.f) status = "no_vertical_bars";
            return;
        }
        bool show = wanted && barHeight > 0.f;
        if (show) {
            auto* frame = il.gcTarget(frameTransform);
            int order = il.ReadValue<int>(getSiblingIndex, frame, -1);
            const int controlsOrder = il.ReadValue<int>(getSiblingIndex, controls, -1);
            int target = controlsOrder - (order < controlsOrder ? 1 : 0);
            show = frame && order >= 0 && target >= 0;
            if (show && order != target) {
                void* args[]{&target};
                show = il.InvokeSetter(setSiblingIndex, frame, args) &&
                    il.ReadValue<int>(getSiblingIndex, frame, -1) + 1 ==
                        il.ReadValue<int>(getSiblingIndex, controls, -1);
            }
        }
        if (show && barHeight != appliedHeight) {
            for (size_t i = 0; i < rectangles.size() && show; ++i) {
                std::array<float, 2> min{0.f, i ? 1.f - barHeight : 0.f};
                std::array<float, 2> max{1.f, i ? 1.f : barHeight};
                void* minArgs[]{min.data()}, *maxArgs[]{max.data()};
                auto* rect = il.gcTarget(rectangles[i]);
                show = il.InvokeSetter(setAnchorMin, rect, minArgs) && il.InvokeSetter(setAnchorMax, rect, maxArgs);
            }
            if (show) appliedHeight = barHeight;
        }
        if (show != enabled) {
            void* args[]{&show};
            if (il.InvokeSetter(setActive, il.gcTarget(root), args)) enabled = show;
        }
        status = enabled ? "visible" : wanted && barHeight > 0.f ? "visibility_write_failed" : "off";
    }

    void Clear(UnityIl2CppBridge& il) {
        if (root) {
            auto* owner = il.gcTarget(root);
            bool off = false;
            void* disable[]{&off}, *args[]{owner};
            if (Exists(il, owner)) {
                il.InvokeSetter(setActive, owner, disable);
                il.Invoke(destroy, nullptr, args);
            }
            il.gcFree(root);
        }
        for (auto& rectangle : rectangles) {
            if (rectangle) il.gcFree(rectangle);
            rectangle = nullptr;
        }
        if (parentHandle) il.gcFree(parentHandle);
        if (controlsHandle) il.gcFree(controlsHandle);
        if (frameTransform) il.gcFree(frameTransform);
        root = controlsHandle = parentHandle = frameTransform = nullptr;
        enabled = attempted = false;
        status = "off";
        appliedHeight = -1.f;
    }
};
}
