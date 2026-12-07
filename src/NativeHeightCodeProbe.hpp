#pragma once

namespace GakuStage {

inline bool ReadHeightProbeBytes(void* output, const void* address, size_t size) {
    __try {
        std::memcpy(output, address, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline std::string InspectHeightImplementation(UnityIl2CppBridge& il, bool depth = false) {
    struct Target { const char* space; const char* type; };
    constexpr Target targets[]{
        {"Campus.Common", "CampusCinemachineHeightController"},
        {"Campus.Common", "CampusCinemachineRelativeScaleController"},
        {"Campus.Common", "CampusVirtualActorController"},
        {"Campus.Common", "CampusActorController"},
        {"Campus.Common.Panorama", "PanoramaCameraHeightCorrectionExtension"},
        {"Campus.Common.Panorama", "SwitchPanoramaCameraHeightCorrectionUtility"},
        {"Cinemachine", "CameraState"},
    };
    constexpr std::string_view methods[]{
        "PostPipelineStageCallback", "GetHumanScale", "get_HumanScale", "GetPrimaryActorController",
        "GetWorldToLocalMatrix", "GetLocalToWorldMatrix", "SetActorController", "SetVirtualActorController",
        "SetCorrection", "ApplyActorRelativeScale", "ApplyRelativeHeight", "SetupTransform",
        "InitializeInitialTransform", "GetHeightCorrectionExtension", "get_CorrectedPosition",
        "get_FinalPosition", "get_FinalOrientation", "get_CorrectedOrientation",
    };
    constexpr Target depthTargets[]{
        {"CanvasRT", "CanvasRenderTextureRendererPass"},
        {"CanvasRT", "CanvasRenderTextureRenderer"},
        {"VL", "VLCinemachineFocusPoint"},
        {"VL.Rendering", "VLDOF"},
        {"Campus.live", "CampusLiveVolumeController"},
    };
    auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
    using EnumerateFields = void*(*)(void*, void**);
    using FieldName = const char*(*)(void*);
    using FieldOffset = size_t(*)(void*);
    if (!assembly || !il.classGetMethods || !il.methodGetName)
        return R"({"ok":false,"error":"IL2CPP metadata unavailable"})";
    const auto fields = reinterpret_cast<EnumerateFields>(GetProcAddress(assembly, "il2cpp_class_get_fields"));
    const auto fieldName = reinterpret_cast<FieldName>(GetProcAddress(assembly, "il2cpp_field_get_name"));
    const auto fieldOffset = reinterpret_cast<FieldOffset>(GetProcAddress(assembly, "il2cpp_field_get_offset"));
    std::string json = R"({"ok":true,"result":{"imageBase":)" +
        std::to_string(reinterpret_cast<uintptr_t>(assembly)) + R"(,"classes":[)";
    bool firstClass = true;
    const auto classes = depth ? std::span<const Target>(depthTargets) : std::span<const Target>(targets);
    for (const auto& target : classes) {
        auto* klass = il.FindClass(target.space, target.type);
        if (!klass) continue;
        if (!std::exchange(firstClass, false)) json += ",";
        json += R"({"type":)" + ExternalPackages::JsonString(std::string(target.space) + "." + target.type) +
            R"(,"fields":{)";
        if (fields && fieldName && fieldOffset) {
            bool first = true;
            void* iterator{};
            while (auto* field = fields(klass, &iterator)) {
                if (!std::exchange(first, false)) json += ",";
                json += ExternalPackages::JsonString(fieldName(field)) + ":" + std::to_string(fieldOffset(field));
            }
        }
        json += R"(},"methods":[)";
        bool first = true;
        void* iterator{};
        while (auto* method = il.classGetMethods(klass, &iterator)) {
            const auto* name = il.methodGetName(method);
            if (!name || (!depth && std::find(std::begin(methods), std::end(methods), name) == std::end(methods))) continue;
            if (depth && std::string_view(target.space) == "CanvasRT" &&
                std::string_view(name) != "Draw3DImage" && std::string_view(name) != "SetupCullingParameters") continue;
            uintptr_t address{};
            if (!ReadHeightProbeBytes(&address, method, sizeof(address)) || !address) continue;
            DWORD64 base{};
            const auto* range = RtlLookupFunctionEntry(address, &base, nullptr);
            const uintptr_t end = range && address < base + range->EndAddress
                ? base + range->EndAddress : address + 128;
            size_t length = std::min<size_t>(end - address, 4096);
            if (depth && std::string_view(target.type) == "VLCinemachineFocusPoint" &&
                std::string_view(name) == "PostPipelineStageCallback") length = std::max<size_t>(length, 0x420);
            if (depth && std::string_view(name) == "Draw3DImage") length = std::max<size_t>(length, 0x1000);
            MEMORY_BASIC_INFORMATION page{};
            if (!VirtualQuery(reinterpret_cast<void*>(address), &page, sizeof(page)) ||
                page.AllocationBase != assembly || page.State != MEM_COMMIT ||
                (page.Protect & (PAGE_GUARD | PAGE_NOACCESS))) continue;
            length = std::min(length, reinterpret_cast<uintptr_t>(page.BaseAddress) + page.RegionSize - address);
            std::array<unsigned char, 4096> data{};
            if (!ReadHeightProbeBytes(data.data(), reinterpret_cast<void*>(address), length)) length = 0;
            if (!std::exchange(first, false)) json += ",";
            json += R"({"name":)" + ExternalPackages::JsonString(name) +
                R"(,"address":)" + std::to_string(address) +
                R"(,"complete":)" + (range && address + length == end ? "true" : "false") +
                R"(,"bytes":")";
            constexpr char hex[] = "0123456789abcdef";
            for (size_t i = 0; i < length; ++i) {
                json += hex[data[i] >> 4];
                json += hex[data[i] & 15];
            }
            json += "\"}";
        }
        json += "]}";
    }
    return json + "]}}";
}

}
