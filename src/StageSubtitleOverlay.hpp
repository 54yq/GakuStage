#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class StageSubtitleOverlay {
    void *subtitleRoot{}, *subtitleLabel{}, *setText{}, *destroy{}, *setActive{};
    void *parentHandle{}, *controlsHandle{}, *getParent{};
    std::string lastSubtitle;
    bool subtitleActive{};
    const char* status = "off";
    ULONGLONG nextCreateAttempt{};

    void *sourceFontHandle{}, *subtitleFontHandle{};

    bool LoadSubtitleFont(UnityIl2CppBridge& il, const std::filesystem::path& path) {
        status = "bundled_font_missing";
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) return false;

        status = "bundled_font_api_unavailable";
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto allocate = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_new"));
        auto newString = reinterpret_cast<void*(*)(const wchar_t*, int)>(
            GetProcAddress(module, "il2cpp_string_new_utf16"));
        auto* fontClass = il.FindClass("UnityEngine", "Font");
        auto* assetClass = il.FindClass("TMPro", "TMP_FontAsset");
        if (!allocate || !newString || !fontClass || !assetClass) return false;
        auto* loadFont = il.FindMethodWithParams(fontClass, "Internal_CreateFontFromPath", 2, "UnityEngine.Font", "String");
        auto* createAsset = il.FindMethodWithParams(assetClass, "CreateFontAsset", 1, "UnityEngine.Font");
        if (!loadFont || !createAsset) return false;

        status = "bundled_font_load_failed";
        auto* source = allocate(fontClass);
        if (!source || !(sourceFontHandle = il.gcNew(source, false))) return false;
        const auto& filename = path.native();
        void* loadArgs[]{source, newString(filename.c_str(), static_cast<int>(filename.size()))};
        if (!loadArgs[1] || !il.InvokeSetter(loadFont, nullptr, loadArgs)) return false;

        status = "bundled_font_asset_creation_failed";
        void* createArgs[]{il.gcTarget(sourceFontHandle)};
        auto* font = il.Invoke(createAsset, nullptr, createArgs);
        subtitleFontHandle = font ? il.gcNew(font, false) : nullptr;
        return subtitleFontHandle != nullptr;
    }

    bool CreateSubtitle(UnityIl2CppBridge& il, void* parent, const std::filesystem::path& fontPath) {
        status = "missing_ui_types";
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* rectangle = il.FindClass("UnityEngine", "RectTransform");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* labelClass = il.FindClass("TMPro", "TextMeshProUGUI");
        auto* textClass = il.FindClass("TMPro", "TMP_Text");
        auto* canvas = il.FindClass("UnityEngine", "Canvas");
        auto* graphic = il.FindClass("UnityEngine.UI", "Graphic");
        auto* object = il.FindClass("UnityEngine", "Object");
        if (!module || !go || !rectangle || !transform || !labelClass || !textClass || !canvas || !graphic || !object) return false;
        auto allocate = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_new"));
        status = "missing_ui_methods";
        auto* ctor = il.FindMethodWithParams(go, ".ctor", 1, "String");
        auto* addComponent = il.FindMethodWithParams(go, "AddComponent", 1, "System.Type");
        auto* getTransform = il.classGetMethod(go, "get_transform", 0);
        auto* findCanvas = il.FindMethodWithParams(go, "GetComponentInChildren", 2, "System.Type", "Boolean");
        auto* getRootCanvas = il.classGetMethod(canvas, "get_rootCanvas", 0);
        auto* getSorting = il.classGetMethod(canvas, "get_sortingOrder", 0);
        auto* setSorting = il.classGetMethod(canvas, "set_sortingOrder", 1);
        auto* setRenderMode = il.classGetMethod(canvas, "set_renderMode", 1);
        setActive = il.classGetMethod(go, "SetActive", 1);
        auto* setParent = il.FindMethodWithParams(transform, "SetParent", 2, "Transform", "Boolean");
        auto* anchorMin = il.classGetMethod(rectangle, "set_anchorMin", 1);
        auto* anchorMax = il.classGetMethod(rectangle, "set_anchorMax", 1);
        auto* size = il.classGetMethod(rectangle, "set_sizeDelta", 1);
        auto* position = il.classGetMethod(rectangle, "set_anchoredPosition", 1);
        auto* setFont = il.classGetMethod(textClass, "set_font", 1);
        auto* setFontSize = il.classGetMethod(textClass, "set_fontSize", 1);
        auto* setAlignment = il.classGetMethod(textClass, "set_alignment", 1);
        auto* setRaycast = il.classGetMethod(graphic, "set_raycastTarget", 1);
        auto* richText = il.classGetMethod(textClass, "set_richText", 1);
        setText = il.FindMethodWithParams(textClass, "set_text", 1, "String");
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        if (!allocate || !ctor || !addComponent || !getTransform || !setActive || !setParent ||
            !setSorting || !setRenderMode || !anchorMin || !anchorMax || !size || !position || !setFont || !setFontSize || !setAlignment ||
            !setRaycast || !richText || !setText || !destroy) return false;
        auto* owner = il.Invoke(il.mComponentGetGo, parent);
        auto* labelType = il.typeGetObject(il.classGetType(labelClass));
        auto* canvasType = il.typeGetObject(il.classGetType(canvas));
        if (!owner || !labelType || !canvasType) return false;
        bool includeInactive = true;
        const auto create = [&](const char* name) -> void* {
            auto* item = allocate(go);
            void* args[]{il.stringNew(name)};
            return item && args[0] && il.InvokeSetter(ctor, item, args) ? item : nullptr;
        };
        status = "game_object_creation_failed";
        auto* root = create("GakuStage Lyrics Canvas");
        if (!root) return false;
        subtitleRoot = il.gcNew(root, false);
        if (!subtitleRoot) {
            void* args[]{root};
            il.Invoke(destroy, nullptr, args);
            return false;
        }
        status = "canvas_creation_failed";
        void* canvasArgs[]{canvasType};
        auto* surface = il.Invoke(addComponent, root, canvasArgs);
        auto* canvasTransform = surface ? il.Invoke(getTransform, root) : nullptr;
        void* photoCanvasArgs[]{canvasType, &includeInactive};
        auto* photoCanvas = il.Invoke(findCanvas, owner, photoCanvasArgs);
        auto* photoRoot = photoCanvas ? il.Invoke(getRootCanvas, photoCanvas) : nullptr;
        int order = std::clamp(il.ReadValue<int>(getSorting, photoRoot, 0) + 1, 1, 32767);
        int overlayMode = 0;
        void* sortArgs[]{&order}, *modeArgs[]{&overlayMode};
        if (!canvasTransform || !il.InvokeSetter(setRenderMode, surface, modeArgs) ||
            !il.InvokeSetter(setSorting, surface, sortArgs)) return false;
        status = "text_component_creation_failed";
        auto* label = create("GakuStage Lyrics");
        if (!label) return false;
        bool off = false;
        void* textArgs[]{labelType};
        auto* text = il.Invoke(addComponent, label, textArgs);
        auto* rect = il.Invoke(getTransform, label);
        void* parentArgs[]{canvasTransform, &off};
        if (!text || !rect || !il.InvokeSetter(setParent, rect, parentArgs)) {
            void* args[]{label};
            il.Invoke(destroy, nullptr, args);
            return false;
        }
        status = "text_layout_failed";
        std::array<float, 2> min{0.08f, 0.035f}, max{0.92f, 0.14f}, zero{};
        void* minArgs[]{min.data()}, *maxArgs[]{max.data()}, *zeroArgs[]{zero.data()};
        float fontSize = 25.f;
        int alignment = 514; // TextAlignmentOptions.Center
        void* fontSizeArgs[]{&fontSize}, *alignArgs[]{&alignment}, *offArgs[]{&off};
        int layer = il.ReadValue<int>(il.mGoGetLayer, owner, 16);
        void* layerArgs[]{&layer};
        if (!il.InvokeSetter(il.mGoSetLayer, root, layerArgs) ||
            !il.InvokeSetter(il.mGoSetLayer, label, layerArgs) || !il.InvokeSetter(anchorMin, rect, minArgs) ||
            !il.InvokeSetter(anchorMax, rect, maxArgs) || !il.InvokeSetter(size, rect, zeroArgs) ||
            !il.InvokeSetter(position, rect, zeroArgs) ||
            !il.InvokeSetter(setFontSize, text, fontSizeArgs) || !il.InvokeSetter(setAlignment, text, alignArgs) ||
            !il.InvokeSetter(setRaycast, text, offArgs) || !il.InvokeSetter(richText, text, offArgs)) return false;
        if (!LoadSubtitleFont(il, fontPath)) return false;
        status = "bundled_font_assignment_failed";
        void* fontArgs[]{il.gcTarget(subtitleFontHandle)};
        if (!fontArgs[0] || !il.InvokeSetter(setFont, text, fontArgs)) return false;
        subtitleLabel = il.gcNew(text, false);
        return subtitleLabel != nullptr;
    }
public:
    void Update(UnityIl2CppBridge& il, void* controls, bool enabled, const std::string& text, const std::filesystem::path& fontPath) {
        if (!controls) {
            Clear(il);
            status = enabled ? "waiting_for_photography_controls" : "off";
            return;
        }
        if (!getParent) {
            auto* transform = il.FindClass("UnityEngine", "Transform");
            if (!transform) return;
            getParent = il.classGetMethod(transform, "get_parent", 0);
        }
        auto* parent = il.Invoke(getParent, controls);
        if (controlsHandle && (il.gcTarget(controlsHandle) != controls ||
                               il.gcTarget(parentHandle) != parent)) Clear(il);
        if (!parent) {
            status = "waiting_for_photography_parent";
            return;
        }
        if (!controlsHandle && text.empty()) status = "no_current_lyric";
        if (!controlsHandle && !text.empty()) {
            controlsHandle = il.gcNew(controls, false);
            parentHandle = il.gcNew(parent, false);
            if (!controlsHandle || !parentHandle) {
                Clear(il);
                return;
            }
        }
        if (!controlsHandle) return;
        if (!subtitleLabel && !text.empty()) {
            const auto now = GetTickCount64();
            if (now < nextCreateAttempt) return;
            if (!CreateSubtitle(il, parent, fontPath)) {
                ClearLabel(il);
                nextCreateAttempt = now + 500;
                return;
            }
            nextCreateAttempt = 0;
        }
        auto* label = subtitleLabel ? il.gcTarget(subtitleLabel) : nullptr;
        if (!label) return;
        status = subtitleActive ? "text_applied" : "no_current_lyric";
        if (text == lastSubtitle) return;
        void* args[]{il.stringNew(text.c_str())};
        if (args[0] && il.InvokeSetter(setText, label, args)) {
            lastSubtitle = text;
            subtitleActive = !text.empty();
            status = subtitleActive ? "text_applied" : "no_current_lyric";
        } else {
            status = "text_write_failed";
        }
    }


    void Clear(UnityIl2CppBridge& il) {
        ClearLabel(il);
        if (controlsHandle) il.gcFree(controlsHandle);
        if (parentHandle) il.gcFree(parentHandle);
        controlsHandle = parentHandle = nullptr;
        nextCreateAttempt = 0;
        status = "off";
    }

    bool Active() const { return subtitleActive; }
    const char* Status() const { return status; }

private:
    void ClearLabel(UnityIl2CppBridge& il) {
        if (subtitleRoot) {
            auto* root = il.gcTarget(subtitleRoot);
            bool off = false;
            void* disable[]{&off}, *args[]{root};
            il.InvokeSetter(setActive, root, disable);
            il.Invoke(destroy, nullptr, args);
            il.gcFree(subtitleRoot);
        }
        if (subtitleLabel) il.gcFree(subtitleLabel);
        for (auto* handle : {subtitleFontHandle, sourceFontHandle}) {
            if (!handle) continue;
            void* args[]{il.gcTarget(handle)};
            if (args[0]) il.Invoke(destroy, nullptr, args);
            il.gcFree(handle);
        }
        subtitleFontHandle = sourceFontHandle = nullptr;
        subtitleRoot = subtitleLabel = nullptr;
        subtitleActive = false;
        lastSubtitle.clear();
    }
};
}
