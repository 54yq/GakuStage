#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class NativeTitanOverlay {
    void *handle{}, *setCamera{}, *getCamera{}, *setEnabled{}, *getMode{}, *setMode{};
    void *subtitleRoot{}, *subtitleLabel{}, *setText{}, *destroy{};
    std::string lastSubtitle;
    bool visible{}, subtitleAttempted{}, subtitleActive{};

    bool CreateSubtitle(UnityIl2CppBridge& il, void* canvas) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* rectangle = il.FindClass("UnityEngine", "RectTransform");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* labelClass = il.FindClass("TMPro", "TextMeshProUGUI");
        auto* settings = il.FindClass("TMPro", "TMP_Settings");
        auto* arrayClass = il.FindClass("System", "Array");
        auto* typeClass = il.FindClass("System", "Type");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!module || !go || !rectangle || !transform || !labelClass || !settings || !arrayClass ||
            !typeClass || !object) return false;
        auto allocate = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_new"));
        auto allocateArray = reinterpret_cast<void*(*)(void*, uintptr_t)>(GetProcAddress(module, "il2cpp_array_new"));
        auto* setItem = il.FindMethodWithParams(arrayClass, "SetValue", 2, "System.Object", "Int32");
        auto* ctor = il.FindMethodWithParams(go, ".ctor", 2, "String", "System.Type[]");
        auto* getTransform = il.classGetMethod(go, "get_transform", 0);
        auto* setParent = il.FindMethodWithParams(transform, "SetParent", 2, "Transform", "Boolean");
        auto* getComponent = il.FindMethodWithParams(go, "GetComponent", 1, "System.Type");
        auto* anchorMin = il.classGetMethod(rectangle, "set_anchorMin", 1);
        auto* anchorMax = il.classGetMethod(rectangle, "set_anchorMax", 1);
        auto* size = il.classGetMethod(rectangle, "set_sizeDelta", 1);
        auto* position = il.classGetMethod(rectangle, "set_anchoredPosition", 1);
        auto* setFont = il.classGetMethod(labelClass, "set_font", 1);
        auto* setFontSize = il.classGetMethod(labelClass, "set_fontSize", 1);
        auto* setAlignment = il.classGetMethod(labelClass, "set_alignment", 1);
        auto* setRaycast = il.classGetMethod(labelClass, "set_raycastTarget", 1);
        auto* richText = il.classGetMethod(labelClass, "set_richText", 1);
        setText = il.FindMethodWithParams(labelClass, "set_text", 1, "String");
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        if (!allocate || !allocateArray || !setItem || !ctor || !getTransform || !setParent || !getComponent ||
            !anchorMin || !anchorMax || !size || !position || !setFont || !setFontSize || !setAlignment ||
            !setRaycast || !richText || !setText || !destroy) return false;
        auto* font = il.Invoke(il.classGetMethod(settings, "get_defaultFontAsset", 0), nullptr);
        auto* owner = il.Invoke(il.mComponentGetGo, canvas);
        auto* parent = owner ? il.Invoke(getTransform, owner) : nullptr;
        auto* rectType = il.typeGetObject(il.classGetType(rectangle));
        auto* labelType = il.typeGetObject(il.classGetType(labelClass));
        if (!font || !parent || !rectType || !labelType) return false;
        auto* types = allocateArray(typeClass, 2);
        int first = 0, second = 1;
        void* firstArgs[]{rectType, &first};
        void* secondArgs[]{labelType, &second};
        if (!il.InvokeSetter(setItem, types, firstArgs) || !il.InvokeSetter(setItem, types, secondArgs)) return false;
        auto* root = allocate(go);
        void* createArgs[]{il.stringNew("GakuStage Lyrics"), types};
        if (!createArgs[0] || !il.InvokeSetter(ctor, root, createArgs)) return false;
        subtitleRoot = il.gcNew(root, false);
        if (!subtitleRoot) {
            void* args[]{root};
            il.Invoke(destroy, nullptr, args);
            return false;
        }
        bool worldPositionStays = false, off = false;
        auto* rect = il.Invoke(getTransform, root);
        void* parentArgs[]{parent, &worldPositionStays};
        std::array<float, 2> min{0.08f, 0.035f}, max{0.92f, 0.14f}, zero{};
        void* minArgs[]{min.data()}, *maxArgs[]{max.data()}, *zeroArgs[]{zero.data()};
        void* textArgs[]{labelType};
        auto* text = il.Invoke(getComponent, root, textArgs);
        float fontSize = 25.f;
        int alignment = 514; // TextAlignmentOptions.Center
        void* fontArgs[]{font}, *fontSizeArgs[]{&fontSize}, *alignArgs[]{&alignment}, *offArgs[]{&off};
        int layer = il.ReadValue<int>(il.mGoGetLayer, owner, 16);
        void* layerArgs[]{&layer};
        if (!il.InvokeSetter(il.mGoSetLayer, root, layerArgs) ||
            !il.InvokeSetter(setParent, rect, parentArgs) || !il.InvokeSetter(anchorMin, rect, minArgs) ||
            !il.InvokeSetter(anchorMax, rect, maxArgs) || !il.InvokeSetter(size, rect, zeroArgs) ||
            !il.InvokeSetter(position, rect, zeroArgs) || !il.InvokeSetter(setFont, text, fontArgs) ||
            !il.InvokeSetter(setFontSize, text, fontSizeArgs) || !il.InvokeSetter(setAlignment, text, alignArgs) ||
            !il.InvokeSetter(setRaycast, text, offArgs) || !il.InvokeSetter(richText, text, offArgs)) return false;
        subtitleLabel = il.gcNew(text, false);
        return subtitleLabel != nullptr;
    }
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

    void WriteSubtitle(UnityIl2CppBridge& il, const std::string& text) {
        auto* canvas = handle && visible ? il.gcTarget(handle) : nullptr;
        if (!subtitleLabel && canvas && !subtitleAttempted && !text.empty()) {
            subtitleAttempted = true;
            if (!CreateSubtitle(il, canvas) && subtitleRoot) {
                void* args[]{il.gcTarget(subtitleRoot)};
                il.Invoke(destroy, nullptr, args);
                il.gcFree(subtitleRoot);
                subtitleRoot = nullptr;
            }
        }
        auto* label = subtitleLabel ? il.gcTarget(subtitleLabel) : nullptr;
        if (!label || text == lastSubtitle) return;
        void* args[]{il.stringNew(text.c_str())};
        if (args[0] && il.InvokeSetter(setText, label, args)) {
            lastSubtitle = text;
            subtitleActive = !text.empty();
        }
    }

    void Clear(UnityIl2CppBridge& il) {
        if (subtitleRoot) {
            void* args[]{il.gcTarget(subtitleRoot)};
            il.Invoke(destroy, nullptr, args);
            il.gcFree(subtitleRoot);
        }
        if (subtitleLabel) il.gcFree(subtitleLabel);
        subtitleRoot = subtitleLabel = nullptr;
        subtitleAttempted = subtitleActive = false;
        lastSubtitle.clear();
        if (handle) {
            Apply(il, nullptr);
            il.gcFree(handle);
        }
        handle = nullptr;
        visible = false;
    }

    bool Active() const { return visible; }
    bool SubtitleActive() const { return visible && subtitleActive; }
};
}
