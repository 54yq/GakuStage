#pragma once
#include "SubtitleLineStyle.hpp"
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class StageSubtitleOverlay {
    SubtitleLineStyle appliedStyle;
    std::filesystem::path appliedFont;
    void *labelRect{}, *setAnchorMin{}, *setAnchorMax{}, *setSize{}, *setPosition{};
    void *materialFloat{}, *materialColor{};
    void *getFontMaterial{}, *enableKeyword{}, *disableKeyword{}, *updateMeshPadding{};
    void *setMaterialDirty{}, *setVerticesDirty{};
    void *setCharacterSpacing{}, *setLineSpacing{};
    void *setFontSize{}, *setAlignment{}, *setColor{}, *setOutline{}, *setOutlineWidth{}, *setFontStyle{};
    void *setWrapping{}, *setAutoSize{}, *setMinSize{}, *setMaxSize{};

    void ApplyStyle(UnityIl2CppBridge& il, void* label, const SubtitleLineStyle& style) {
        auto* rect = il.gcTarget(labelRect);
        const auto box=style.Layout();
        std::array<float, 2> min{box.left,box.anchorY};
        std::array<float, 2> max{box.right,box.anchorY};
        std::array<float, 2> size{0,box.height},zero{};
        auto set = [&](void* method, void* target, auto value) {
            void* args[]{&value};
            if (method) il.InvokeSetter(method, target, args);
        };
        set(setAnchorMin, rect, min);
        set(setAnchorMax, rect, max);
        set(setSize, rect, size);
        set(setPosition, rect, zero);
        set(setFontSize, label, style.size);
        // Let TMP measure with the active font, fallback glyphs and character spacing.
        if (setAutoSize && setMinSize && setMaxSize && setWrapping) {
            set(setWrapping, label, false);
            set(setMinSize, label, 1.f);
            set(setMaxSize, label, style.size);
            set(setAutoSize, label, true);
        }
        set(setCharacterSpacing, label, style.characterSpacing);
        set(setLineSpacing, label, style.lineSpacing);
        set(setAlignment, label, style.alignment);
        set(setColor, label, style.color);
        set(setFontStyle, label, style.fontStyle);
        set(setOutline, label, style.outline);
        set(setOutlineWidth, label, style.outlineWidth);
        auto* material = il.Invoke(getFontMaterial, label);
        if (material) {
            const auto property = [&](void* method, const char* name, auto value) {
                void* args[]{il.stringNew(name), &value};
                if (method && args[0]) il.InvokeSetter(method, material, args);
            };
            const auto keyword = [&](const char* name, bool enabled) {
                void* args[]{il.stringNew(name)};
                auto* toggle = enabled ? enableKeyword : disableKeyword;
                if (toggle && args[0]) il.InvokeSetter(toggle, material, args);
            };
            const std::array<float, 4> outline{
                style.outline[0] / 255.f, style.outline[1] / 255.f, style.outline[2] / 255.f, style.outline[3] / 255.f};
            property(materialColor, "_OutlineColor", outline);
            property(materialFloat, "_OutlineWidth", style.outlineWidth);
            keyword("OUTLINE_ON", style.outlineWidth > 0);
            if (style.shadowEnabled) {
                property(materialColor, "_UnderlayColor", style.shadowColor);
                property(materialFloat, "_UnderlayOffsetX", style.shadowOffsetX);
                property(materialFloat, "_UnderlayOffsetY", style.shadowOffsetY);
                property(materialFloat, "_UnderlayDilate", style.shadowDilate);
                property(materialFloat, "_UnderlaySoftness", style.shadowSoftness);
            }
            keyword("UNDERLAY_ON", style.shadowEnabled);
        }
        if (updateMeshPadding) il.InvokeSetter(updateMeshPadding, label, nullptr);
        if (setMaterialDirty) il.InvokeSetter(setMaterialDirty, label, nullptr);
        if (setVerticesDirty) il.InvokeSetter(setVerticesDirty, label, nullptr);
        appliedStyle = style;
    }

    void *subtitleRoot{}, *subtitleLabel{}, *setText{}, *destroy{}, *setActive{};
    void *parentHandle{}, *controlsHandle{}, *getParent{};
    std::string lastSubtitle;
    bool subtitleActive{};
    const char* status = "off";
    ULONGLONG nextCreateAttempt{};

    void *sourceFontHandle{}, *subtitleFontHandle{};
    bool ownsFont = false;

    static void* FindLoadedAsset(UnityIl2CppBridge& il, const char* ns, const char* type, const wchar_t* name) {
        auto* klass = il.FindClass(ns, type);
        if (!klass || !il.mFindResources) return nullptr;
        void* args[]{il.typeGetObject(il.classGetType(klass))};
        auto* assets = args[0] ? il.Invoke(il.mFindResources, nullptr, args) : nullptr;
        if (!assets) return nullptr;
        const auto* entries = reinterpret_cast<void* const*>(reinterpret_cast<const char*>(assets) + 0x20);
        for (uintptr_t i = 0, end = il.arrayLength(assets); i < end; ++i) {
            if (entries[i] && LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, entries[i])) == name)
                return entries[i];
        }
        return nullptr;
    }

    bool LoadSubtitleFont(UnityIl2CppBridge& il, const std::filesystem::path& path) {
        ownsFont = true;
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
        if (!loadArgs[1]) return false;
        void* exception = nullptr;
        il.runtimeInvoke(loadFont, nullptr, loadArgs, &exception);
        if (exception) return false;

        status = "bundled_font_asset_creation_failed";
        void* createArgs[]{il.gcTarget(sourceFontHandle)};
        auto* font = il.Invoke(createAsset, nullptr, createArgs);
        subtitleFontHandle = font ? il.gcNew(font, false) : nullptr;
        return subtitleFontHandle != nullptr;
    }

    bool CreateSubtitle(UnityIl2CppBridge& il, void* parent, const std::filesystem::path& fontPath, const std::filesystem::path& fallbackFont, bool nativeFont) {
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
        setAnchorMin = il.classGetMethod(rectangle, "set_anchorMin", 1);
        setAnchorMax = il.classGetMethod(rectangle, "set_anchorMax", 1);
        setSize = il.classGetMethod(rectangle, "set_sizeDelta", 1);
        setPosition = il.classGetMethod(rectangle, "set_anchoredPosition", 1);
        auto* setFont = il.classGetMethod(textClass, "set_font", 1);
        setFontSize = il.classGetMethod(textClass, "set_fontSize", 1);
        setWrapping = il.classGetMethod(textClass, "set_enableWordWrapping", 1);
        setAutoSize = il.classGetMethod(textClass, "set_enableAutoSizing", 1);
        setMinSize = il.classGetMethod(textClass, "set_fontSizeMin", 1);
        setMaxSize = il.classGetMethod(textClass, "set_fontSizeMax", 1);
        setCharacterSpacing = il.classGetMethod(textClass, "set_characterSpacing", 1);
        setLineSpacing = il.classGetMethod(textClass, "set_lineSpacing", 1);
        setAlignment = il.classGetMethod(textClass, "set_alignment", 1);
        setColor = il.classGetMethod(textClass, "set_color", 1);
        auto* materialClass = il.FindClass("UnityEngine", "Material");
        materialFloat = il.FindMethodWithParams(materialClass, "SetFloat", 2, "String", "Single");
        materialColor = il.FindMethodWithParams(materialClass, "SetColor", 2, "String", "Color");
        getFontMaterial = il.classGetMethod(textClass, "get_fontMaterial", 0);
        enableKeyword = il.FindMethodWithParams(materialClass, "EnableKeyword", 1, "String");
        disableKeyword = il.FindMethodWithParams(materialClass, "DisableKeyword", 1, "String");
        updateMeshPadding = il.classGetMethod(labelClass, "UpdateMeshPadding", 0);
        setMaterialDirty = il.classGetMethod(labelClass, "SetMaterialDirty", 0);
        setVerticesDirty = il.classGetMethod(labelClass, "SetVerticesDirty", 0);
        setOutline = il.classGetMethod(textClass, "set_outlineColor", 1);
        setOutlineWidth = il.classGetMethod(textClass, "set_outlineWidth", 1);
        setFontStyle = il.classGetMethod(textClass, "set_fontStyle", 1);
        auto* setRaycast = il.classGetMethod(graphic, "set_raycastTarget", 1);
        auto* richText = il.classGetMethod(textClass, "set_richText", 1);
        setText = il.FindMethodWithParams(textClass, "set_text", 1, "String");
        destroy = il.FindMethodWithParams(object, "Destroy", 1, "UnityEngine.Object");
        if (!allocate || !ctor || !addComponent || !getTransform || !setActive || !setParent ||
            !setSorting || !setRenderMode || !setAnchorMin || !setAnchorMax || !setSize || !setPosition || !setFont || !setFontSize || !setAlignment ||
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
        if (auto* scalerClass = il.FindClass("UnityEngine.UI", "CanvasScaler")) {
            void* scalerArgs[]{il.typeGetObject(il.classGetType(scalerClass))};
            auto* scaler = scalerArgs[0] ? il.Invoke(addComponent, root, scalerArgs) : nullptr;
            auto* setMode = il.classGetMethod(scalerClass, "set_uiScaleMode", 1);
            auto* setReference = il.classGetMethod(scalerClass, "set_referenceResolution", 1);
            int scaleWithScreen = 1;
            std::array<float, 2> reference{1920, 1080};
            void* scalingArgs[]{&scaleWithScreen}, *referenceArgs[]{reference.data()};
            if (scaler && setMode && setReference) {
                il.InvokeSetter(setReference, scaler, referenceArgs);
                il.InvokeSetter(setMode, scaler, scalingArgs);
            }
        }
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
        void* offArgs[]{&off};
        int layer = il.ReadValue<int>(il.mGoGetLayer, owner, 16);
        void* layerArgs[]{&layer};
        if (!il.InvokeSetter(il.mGoSetLayer, root, layerArgs) ||
            !il.InvokeSetter(il.mGoSetLayer, label, layerArgs) ||
            !il.InvokeSetter(setRaycast, text, offArgs) || !il.InvokeSetter(richText, text, offArgs)) return false;
        if (nativeFont) {
            auto* native = FindLoadedAsset(il, "TMPro", "TMP_FontAsset", L"CampusNormalJp");
            if (native) subtitleFontHandle = il.gcNew(native, false);
        }
        if (!subtitleFontHandle && !LoadSubtitleFont(il, fontPath)) {
            ReleaseFont(il);
            if (fontPath == fallbackFont || !LoadSubtitleFont(il, fallbackFont)) return false;
        }
        status = "bundled_font_assignment_failed";
        void* fontArgs[]{il.gcTarget(subtitleFontHandle)};
        if (!fontArgs[0] || !il.InvokeSetter(setFont, text, fontArgs)) return false;
        if (nativeFont && !ownsFont) {
            auto* material = FindLoadedAsset(il, "UnityEngine", "Material", L"Campus-Normal Shadow");
            auto* setShared = il.classGetMethod(textClass, "set_fontSharedMaterial", 1);
            void* materialArgs[]{material};
            if (material && setShared) il.InvokeSetter(setShared, text, materialArgs);
        }
        // The full SDF shader computes the outline without an OUTLINE_ON shader variant.
        // Keep the font's atlas and other properties by changing only this label's material instance.
        auto* shaderClass = il.FindClass("UnityEngine", "Shader");
        auto* findShader = shaderClass ? il.classGetMethod(shaderClass, "Find", 1) : nullptr;
        auto* setShader = materialClass ? il.classGetMethod(materialClass, "set_shader", 1) : nullptr;
        void* shaderName[]{il.stringNew("TextMeshPro/Distance Field")};
        auto* shader = shaderName[0] ? il.Invoke(findShader, nullptr, shaderName) : nullptr;
        auto* material = shader ? il.Invoke(getFontMaterial, text) : nullptr;
        void* shaderArgs[]{shader};
        if (material && setShader) il.InvokeSetter(setShader, material, shaderArgs);

        subtitleLabel = il.gcNew(text, false);
        labelRect = il.gcNew(rect, false);
        return subtitleLabel && labelRect;
    }
public:
    void Update(UnityIl2CppBridge& il, void* controls, bool enabled, const std::string& text, const std::filesystem::path& fontPath, const std::filesystem::path& fallbackFont,
                const SubtitleLineStyle& style) {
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
        if (subtitleLabel && (appliedFont != fontPath || appliedStyle.font != style.font)) {
            ClearLabel(il);
            nextCreateAttempt = 0;
        }
        bool created = false;
        if (!subtitleLabel && !text.empty()) {
            const auto now = GetTickCount64();
            if (now < nextCreateAttempt) return;
            if (!CreateSubtitle(il, parent, fontPath, fallbackFont, style.font == "native")) {
                ClearLabel(il);
                nextCreateAttempt = now + 500;
                return;
            }
            nextCreateAttempt = 0;
            appliedFont = fontPath;
            created = true;
        }
        auto* label = subtitleLabel ? il.gcTarget(subtitleLabel) : nullptr;
        if (!label) return;
        if (created || appliedStyle != style) ApplyStyle(il, label, style);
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
        if (labelRect) il.gcFree(labelRect);
        labelRect = nullptr;
        ReleaseFont(il);
        subtitleRoot = subtitleLabel = nullptr;
        subtitleActive = false;
        lastSubtitle.clear();
    }

    void ReleaseFont(UnityIl2CppBridge& il) {
        for (auto* handle : {subtitleFontHandle, sourceFontHandle}) {
            if (!handle) continue;
            void* args[]{il.gcTarget(handle)};
            if (ownsFont && args[0]) il.Invoke(destroy, nullptr, args);
            il.gcFree(handle);
        }
        subtitleFontHandle = sourceFontHandle = nullptr;
        ownsFont = false;
    }
};
}
