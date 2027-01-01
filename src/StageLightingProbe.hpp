#include <span>

#pragma once
#include "NativeFocusVolume.hpp"
#include "StageShotPhysicsPolicy.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <string_view>
#include <cmath>
#include <optional>

namespace GakuStage {
class StageLightingProbe {
    friend struct CameraFineTest;
public:
    using Rotation = std::array<float, 4>;
    struct Light {
        float intensity{NAN};
        Rotation rotation{NAN,NAN,NAN,NAN};
        bool enabled{};
    };
    struct SpotLight {
        Light light;
        std::array<float, 3> position{NAN, NAN, NAN};
        std::array<float, 4> color{NAN, NAN, NAN, NAN};
        float range{NAN}, angle{NAN};
        int mask{-1};
        uint32_t renderingLayerMask{};
        std::optional<uint32_t> urpLightLayers, urpShadowLayers;
        bool found{};
    };
    using SpotLights = std::array<SpotLight, 5>;
    struct ActorPose {
        int id{};
        std::array<float,3> root{NAN,NAN,NAN}, hips{NAN,NAN,NAN}, head{NAN,NAN,NAN};
    };
    struct Clock {
        double stage{-1.}, light{-1.}, equipment{-1.};
        bool playing{};
        float expectedIntensity{NAN};
        Light afterTimeline;
        SpotLights spotsAfterTimeline;
        ActorPose actorAfterTimeline;
    };
private:
    struct ActorLight {
        bool available{}, active{};
        std::array<float,2> angle{NAN,NAN}, rimAngle{NAN,NAN};
        std::array<float,4> color{NAN,NAN,NAN,NAN}, shade{NAN,NAN,NAN,NAN}, rim{NAN,NAN,NAN,NAN};
        std::array<float,4> fill{NAN,NAN,NAN,NAN};
        float additional{NAN}, gi{NAN}, rimPower{NAN};
    };
    struct ActorShadow {
        bool active{};
        std::array<float, 2> direction{NAN, NAN};
        float strength{NAN}, offset{NAN};
        int mode{-1};
    };
    enum class DepthValueType { Float, Integer, Boolean };
    struct DepthField {
        const char* name;
        DepthValueType type;
    };
    static constexpr std::array depthParameters{
        DepthField{"focalPoint", DepthValueType::Float},
        DepthField{"fNumber", DepthValueType::Float},
        DepthField{"focalSize", DepthValueType::Float},
        DepthField{"maxBlurSpread", DepthValueType::Float},
        DepthField{"quality", DepthValueType::Integer},
        DepthField{"foregroundBlurExtrude", DepthValueType::Float},
        DepthField{"useFNumber", DepthValueType::Boolean},
        DepthField{"smoothness", DepthValueType::Float},
        DepthField{"bladeCount", DepthValueType::Integer},
        DepthField{"bladeCurvature", DepthValueType::Float},
        DepthField{"bladeRotation", DepthValueType::Float},
    };
    struct DepthOfField {
        bool available{}, active{};
        struct Parameter { float value{NAN}; bool present{}, overridden{}; };
        std::array<Parameter, depthParameters.size()> parameters{};
    };
    struct Frame {
        int frame{-1}, shot{-1}, updates{};
        Clock clock;
        Light beforeRender, afterCorrection;
        ActorLight beforeBlend, afterBlend;
        ActorShadow shadowAfterBlend;
        DepthOfField depthAfterBlend;
        SpotLights spotsAtCameraBegin, spotsAfterBlend;
        int volumeMask{};
        std::optional<bool> cameraPostProcessing, fastRendering, bloomAfterBlend, colorAdjustmentsAfterBlend;
        float bloomIntensity{NAN}, bloomThreshold{NAN}, postExposure{NAN};
        float postContrast{NAN}, postSaturation{NAN}, postHueShift{NAN};
        std::array<float, 4> postColorFilter{NAN, NAN, NAN, NAN};
        const char* beforeSource{"unavailable"};
        const char* afterSource{"unavailable"};
        double renderTime{-1.}, cameraTime{-1.};
        std::array<float, 3> cameraPosition{NAN, NAN, NAN};
        ActorPose actorAtRender;
    };
    using Update = void(*)(void*,void*,void*,int32_t,const void*);
    inline static Update original{};
    inline static std::atomic<StageLightingProbe*> observer{};
    UnityIl2CppBridge* bridge{};
    GakuHookService hooks{};
    void* target{};
    DWORD unityThread{};
    int budget{}, currentFrame{-1}, blendHits{};
    void *renderCamera{}, *nativeCameraHandle{}, *nativeDirectorHandle{}, *nativeDirectorTime{};
    bool nativeCapture{}, watchSpotlights{}, movementRootSpotlight{};
    size_t fixtureCount{3};
    std::array<void*, 5> spotHandles{};
    inline static constexpr std::array<const wchar_t*, 5> spotNames{
        L"Spot Light_C", L"Spot Light_L", L"Spot Light_R", L"Spot Light_S", L"Point Light_Actor"};
    std::array<std::optional<bool>, 5> fixtureEnabledLeases{};
    std::vector<void*> otherLightLeases;
    uint64_t fixtureDeadline{};
    void *bloomType{}, *colorAdjustmentsType{}, *getCameraPostProcessing{}, *getFastRendering{};
    bool suppressBloom{}, bloomObserved{}, bloomActive{};
    std::vector<void*> bloomLeases;
    std::string receiverLayers{"[]"};
    std::string otherLightsInventory{"[]"};
    std::string sampledCameraPipeline{"null"};
    using SetupLightsFn = void(*)(void*, void*, const void*, const void*);
    using UpdateVisibleLightsFn = void(*)(const void*, const void*);
    using RenderStencilSpotLightsFn = void(*)(void*, void*, const void*, const void*, bool, const void*);
    inline static RenderStencilSpotLightsFn originalStencilSpotLights{};
    using InitializeRenderingDataFn = void(*)(void*, const void*, const void*, void*, void*, const void*);
    inline static SetupLightsFn originalSetupLights{}, originalRendererSetup{}, originalDebugPass{},
        originalRenderGeometry{}, originalExecuteDeferred{};
    inline static InitializeRenderingDataFn originalInitializeRenderingData{};
    inline static UpdateVisibleLightsFn originalVisibleLights{};
    inline static thread_local bool insideTargetDebugPass{};
    void *setupLightsTarget{}, *rendererSetupTarget{}, *initializeRenderingDataTarget{}, *debugPassTarget{}, *updateVisibleTarget{};
    size_t cameraOffset{}, visibleArrayOffset{}, visibleLightSize{}, lightIdOffset{}, arrayLengthOffset{};
    int visibleTargetId{};
    void *renderGeometryTarget{}, *executeDeferredTarget{}, *stencilSpotTarget{};
    std::optional<size_t> finalColorOffset, geometryLayerMaskOffset, geometryRenderingLayersOffset,
        stencilListOffset, stencilOffsetsOffset;
    int lightStencilIndex{-1}, stencilCount{-1}, spotListStart{-1}, spotListEnd{-1};
    std::optional<uint32_t> geometryLayerMask, geometryRenderingLayers;
    std::optional<bool> cameraFastRendering;
    struct VisibleSample {
        std::atomic_uint entered{}, unityThread{}, readableData{}, matchedCamera{}, readArrays{};
        int count{-1}, index{-1}, frame{-1};
        bool supportsLightLayers{};
        int additionalLightsCount{-1};
        std::array<float, 4> finalColor{NAN,NAN,NAN,NAN};
        void Reset() {
            entered = unityThread = readableData = matchedCamera = readArrays = 0;
            count = index = frame = additionalLightsCount = -1;
            supportsLightLayers = false;
            finalColor = {NAN,NAN,NAN,NAN};
        }
        std::string Json() const {
            return R"({"entered":)" + std::to_string(entered.load()) +
                R"(,"unityThread":)" + std::to_string(unityThread.load()) +
                R"(,"readableData":)" + std::to_string(readableData.load()) +
                R"(,"matchedCamera":)" + std::to_string(matchedCamera.load()) +
                R"(,"readArrays":)" + std::to_string(readArrays.load()) +
                R"(,"frame":)" + std::to_string(frame) + R"(,"count":)" + std::to_string(count) +
                R"(,"index":)" + std::to_string(index) +
                R"(,"additionalLightsCount":)" + std::to_string(additionalLightsCount) +
                R"(,"supportsLightLayers":)" + (additionalLightsCount < 0 ? "null" : supportsLightLayers ? "true" : "false") +
                R"(,"finalColor":)" + Array(finalColor) + "}";
        }
    };
    VisibleSample setupLightsSample, rendererSetupSample, initializeRenderingDataSample, debugPassSample, debugUpdateSample,
        geometrySample, deferredSample, stencilSample;
    std::optional<size_t> additionalLightsCountOffset, supportLayersOffset;

    template<class T> static T ReadRenderField(const void* object, size_t offset) {
        T value{};
        std::memcpy(&value, static_cast<const unsigned char*>(object) + offset, sizeof(T));
        return value;
    }

    static bool ReadableRenderMemory(const void* address, size_t bytes) {
        MEMORY_BASIC_INFORMATION region{};
        if (!address || !VirtualQuery(address, &region, sizeof(region)) || region.State != MEM_COMMIT ||
            (region.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
        const auto start = reinterpret_cast<uintptr_t>(address);
        const auto base = reinterpret_cast<uintptr_t>(region.BaseAddress);
        return start >= base && start - base <= region.RegionSize &&
            bytes <= region.RegionSize - (start - base);
    }

    bool IsTargetRenderCamera(const void* renderingData, VisibleSample& sample) {
        ++sample.entered;
        if (GetCurrentThreadId() != unityThread) return false;
        ++sample.unityThread;
        if (!Recording() || !visibleTargetId ||
            !ReadableRenderMemory(renderingData, cameraOffset + sizeof(void*))) return false;
        ++sample.readableData;
        auto* camera = ReadRenderField<void*>(renderingData, cameraOffset);
        auto* expected = nativeCapture ? bridge->gcTarget(nativeCameraHandle) : renderCamera;
        if (!expected) expected = bridge->Invoke(bridge->mCameraMain, nullptr);
        if (!camera || camera != expected) return false;
        ++sample.matchedCamera;
        return true;
    }

    void SampleVisibleArray(const void* array, VisibleSample& sample) {
        if (!ReadableRenderMemory(array, arrayLengthOffset + sizeof(int))) return;
        const auto* buffer = ReadRenderField<const unsigned char*>(array, 0);
        const int length = ReadRenderField<int>(array, arrayLengthOffset);
        if (length < 0 || length > 8192 ||
            (length && !ReadableRenderMemory(buffer, static_cast<size_t>(length) * visibleLightSize))) return;
        ++sample.readArrays;
        sample.count = length;
        sample.index = -1;
        sample.finalColor = {NAN,NAN,NAN,NAN};
        for (int i = 0; i < length; ++i) {
            const auto* light = buffer + static_cast<size_t>(i) * visibleLightSize;
            if (ReadRenderField<int>(light, lightIdOffset) == visibleTargetId) {
                sample.index = i;
                if (finalColorOffset) sample.finalColor = ReadRenderField<std::array<float, 4>>(light, *finalColorOffset);
                break;
            }
        }
        sample.frame = bridge->ReadValue<int>(frameCount, nullptr, -1);
    }

    void SampleRendererLights(const void* renderingData, VisibleSample& sample) {
        if (!IsTargetRenderCamera(renderingData, sample)) return;
        const auto* bytes = static_cast<const unsigned char*>(renderingData);
        SampleVisibleArray(bytes + visibleArrayOffset, sample);
        if (additionalLightsCountOffset && supportLayersOffset &&
            ReadableRenderMemory(bytes + *additionalLightsCountOffset, sizeof(int)) &&
            ReadableRenderMemory(bytes + *supportLayersOffset, sizeof(bool))) {
            sample.additionalLightsCount = ReadRenderField<int>(bytes, *additionalLightsCountOffset);
            sample.supportsLightLayers = ReadRenderField<bool>(bytes, *supportLayersOffset);
        }
    }

    static void InitializeRenderingDataDetour(void* settings, const void* camera, const void* cullResults,
                                              void* cmd, void* renderingData, const void* method) {
        originalInitializeRenderingData(settings, camera, cullResults, cmd, renderingData, method);
        if (auto* self = observer.load(std::memory_order_acquire))
            self->SampleRendererLights(renderingData, self->initializeRenderingDataSample);
    }

    static void SetupLightsDetour(void* renderer, void* context, const void* renderingData, const void* method) {
        auto* self = observer.load(std::memory_order_acquire);
        if (self) self->SampleRendererLights(renderingData, self->setupLightsSample);
        originalSetupLights(renderer, context, renderingData, method);
    }

    static void RendererSetupDetour(void* renderer, void* context, const void* renderingData, const void* method) {
        auto* self = observer.load(std::memory_order_acquire);
        if (self) self->SampleRendererLights(renderingData, self->rendererSetupSample);
        originalRendererSetup(renderer, context, renderingData, method);
    }

    static void RenderGeometryDetour(void* pass, void* context, const void* renderingData, const void* method) {
        if (auto* self = observer.load(std::memory_order_acquire)) {
            if (self->IsTargetRenderCamera(renderingData, self->geometrySample)) {
                self->SampleVisibleArray(static_cast<const unsigned char*>(renderingData) + self->visibleArrayOffset,
                                         self->geometrySample);
                if (self->geometryLayerMaskOffset && self->geometryRenderingLayersOffset &&
                    ReadableRenderMemory(pass, *self->geometryRenderingLayersOffset + sizeof(uint32_t))) {
                    self->geometryLayerMask = ReadRenderField<uint32_t>(pass, *self->geometryLayerMaskOffset);
                    self->geometryRenderingLayers = ReadRenderField<uint32_t>(pass, *self->geometryRenderingLayersOffset);
                }
            }
        }
        originalRenderGeometry(pass, context, renderingData, method);
    }

    static void ExecuteDeferredDetour(void* lights, void* context, const void* renderingData, const void* method) {
        if (auto* self = observer.load(std::memory_order_acquire))
            self->SampleRendererLights(renderingData, self->deferredSample);
        originalExecuteDeferred(lights, context, renderingData, method);
    }

    std::span<const uint16_t> ReadStencilArray(const void* lights, std::optional<size_t> fieldOffset) {
        if (!fieldOffset || !ReadableRenderMemory(lights, *fieldOffset + arrayLengthOffset + sizeof(int))) return {};
        const auto* array = static_cast<const unsigned char*>(lights) + *fieldOffset;
        const auto* buffer = ReadRenderField<const uint16_t*>(array, 0);
        const int length = ReadRenderField<int>(array, arrayLengthOffset);
        if (length <= 0 || length > 8192 ||
            !ReadableRenderMemory(buffer, static_cast<size_t>(length) * sizeof(uint16_t))) return {};
        return {buffer, static_cast<size_t>(length)};
    }

    static void StencilSpotLightsDetour(void* lights, void* cmd, const void* renderingData,
                                       const void* visibleLights, bool complexity, const void* method) {
        if (auto* self = observer.load(std::memory_order_acquire)) {
            if (!complexity && self->IsTargetRenderCamera(renderingData, self->stencilSample)) {
                self->SampleVisibleArray(visibleLights, self->stencilSample);
                const auto list = self->ReadStencilArray(lights, self->stencilListOffset);
                const auto offsets = self->ReadStencilArray(lights, self->stencilOffsetsOffset);
                self->stencilCount = list.empty() ? -1 : static_cast<int>(list.size());
                self->lightStencilIndex = -1;
                self->spotListStart = self->spotListEnd = -1;
                if (!list.empty() && offsets.size() >= 3) {
                    // LightType.Spot is 0. The next offset greater than its start ends its partition.
                    const size_t start = offsets[0];
                    if (start < list.size()) {
                        size_t end = list.size();
                        for (auto offset : offsets)
                            if (offset > start && offset < end) end = offset;
                        self->spotListStart = static_cast<int>(start);
                        self->spotListEnd = static_cast<int>(end);
                        for (size_t i = start; i < end; ++i)
                            if (list[i] == self->stencilSample.index) {
                                self->lightStencilIndex = static_cast<int>(i);
                                break;
                            }
                    }
                }
            }
        }
        originalStencilSpotLights(lights, cmd, renderingData, visibleLights, complexity, method);
    }

    static void DebugPassDetour(void* feature, void* renderer, const void* renderingData, const void* method) {
        auto* self = observer.load(std::memory_order_acquire);
        const bool saved = insideTargetDebugPass;
        insideTargetDebugPass = self && self->IsTargetRenderCamera(renderingData, self->debugPassSample);
        originalDebugPass(feature, renderer, renderingData, method);
        insideTargetDebugPass = saved;
    }

    static void VisibleLightsDetour(const void* array, const void* method) {
        auto* self = observer.load(std::memory_order_acquire);
        if (self) {
            ++self->debugUpdateSample.entered;
            if (insideTargetDebugPass) {
                ++self->debugUpdateSample.matchedCamera;
                self->SampleVisibleArray(array, self->debugUpdateSample);
            }
        }
        originalVisibleLights(array, method);
    }

    // Observe the enclosing pass. GakuActors owns SetupActorLighting and
    // restores temporary controller indices before Execute returns.
    inline static SetupLightsFn originalActorPass{};
    void* actorPassTarget{};
    VisibleSample actorPassSample;
    std::string actorResult{"null"};
    void* (*boxedField)(void*,void*){};
    void *controllersField{}, *constantField{}, *keywordField{}, *cookieField{}, *keywordEnabled{};
    struct BufferPart { const char* name; size_t offset{}, bytes{}; };
    std::array<BufferPart,5> actorParts{{{"_LightData"},{"_LightColors"},{"_LightPositions"},
                                       {"_LightDirections"},{"_LightAttenuations"}}};

    std::string ActorResult(void* pass) {
        auto& il = *bridge;
        auto keyword = [&](void* field) -> std::string {
            auto* value = field ? boxedField(field,pass) : nullptr;
            if (!value || !keywordEnabled) return "null";
            void* args[]{value};
            int8_t enabled = il.ReadValue<int8_t>(keywordEnabled,nullptr,-1,args);
            return enabled < 0 ? "null" : enabled ? "true" : "false";
        };
        std::string result = R"({"additionalKeyword":)" + keyword(keywordField) +
            R"(,"cookieKeyword":)" + keyword(cookieField) + R"(,"controllersAfterExecute":)";
        auto* list = controllersField ? boxedField(controllersField,pass) : nullptr;
        auto* cls = list ? il.objectGetClass(list) : nullptr;
        int count = cls ? il.ReadValue<int>(il.classGetMethod(cls,"get_Count",0),list,-1) : -1;
        auto* item = cls ? il.classGetMethod(cls,"get_Item",1) : nullptr;
        if (!item || count < 0 || count > 128) result += "null";
        else {
            result += "[";
            for (int i=0;i<count;++i) {
                if (i) result += ",";
                void* args[]{&i};
                auto* actor = il.Invoke(item,list,args);
                if (!actor) { result += "null"; continue; }
                auto* type = il.objectGetClass(actor);
                auto read = [&](const char* name) {
                    return std::to_string(il.ReadValue<int>(il.classGetMethod(type,name,0),actor,-1));
                };
                result += R"({"instance":)" + read("GetInstanceID") + R"(,"index":)" + read("get_index") + "}";
            }
            result += "]";
        }
        auto* boxed = constantField ? boxedField(constantField,pass) : nullptr;
        auto* data = boxed ? il.objectUnbox(boxed) : nullptr;
        if (data) for (const auto& part : actorParts) {
            if (!part.bytes) continue;
            // Preserve integer counts and float bits without emitting NaN in JSON.
            result += ",\"" + std::string(part.name) + "\":[";
            for (size_t i=0;i<part.bytes;i+=4) {
                if (i) result += ",";
                result += std::to_string(ReadRenderField<uint32_t>(data,part.offset+i));
            }
            result += "]";
        }
        return result + "}";
    }

    static void ActorPassDetour(void* pass, void* context, const void* renderingData, const void* method) {
        originalActorPass(pass,context,renderingData,method);
        auto* self = observer.load(std::memory_order_acquire);
        if (!self || !self->IsTargetRenderCamera(renderingData,self->actorPassSample)) return;
        try {
            self->actorPassSample.frame = self->bridge->ReadValue<int>(self->frameCount,nullptr,-1);
            self->actorResult = self->ActorResult(pass);
        } catch (...) { self->actorResult = "null"; }
    }

    bool InstallVisibleLights(UnityIl2CppBridge& il) {
        if (setupLightsTarget) return true;
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        const auto field = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
        const auto offset = reinterpret_cast<size_t(*)(void*)>(GetProcAddress(assembly, "il2cpp_field_get_offset"));
        const auto fieldType = reinterpret_cast<const void*(*)(void*)>(GetProcAddress(assembly, "il2cpp_field_get_type"));
        const auto typeClass = reinterpret_cast<void*(*)(const void*)>(GetProcAddress(assembly, "il2cpp_class_from_type"));
        const auto valueSize = reinterpret_cast<int(*)(void*,uint32_t*)>(GetProcAddress(assembly, "il2cpp_class_value_size"));
        if (!field || !offset || !fieldType || !typeClass || !valueSize) return false;
        auto* data = il.FindClass("UnityEngine.Rendering.Universal", "RenderingData");
        auto* camera = il.FindClass("UnityEngine.Rendering.Universal", "CameraData");
        auto* lightData = il.FindClass("UnityEngine.Rendering.Universal", "LightData");
        auto* visible = il.FindClass("UnityEngine.Rendering", "VisibleLight");
        auto* renderer = il.FindClass("VL.Rendering", "VLSRPRenderer");
        if (!data || !camera || !lightData || !visible || !renderer) return false;
        auto* lights = field(lightData, "visibleLights");
        auto* array = lights ? typeClass(fieldType(lights)) : nullptr;
        if (!array) return false;
        const auto delta = [&](void* klass, const char* first, const char* name) -> std::optional<size_t> {
            auto* base = field(klass, first);
            auto* member = field(klass, name);
            if (!base || !member || offset(member) < offset(base)) return {};
            return offset(member) - offset(base);
        };
        const auto cam = delta(data, "commandBuffer", "cameraData");
        const auto camMember = delta(camera, "m_ViewMatrix", "camera");
        const auto light = delta(data, "commandBuffer", "lightData");
        const auto visibleMember = delta(lightData, "mainLightIndex", "visibleLights");
        const auto length = delta(array, "m_Buffer", "m_Length");
        const auto id = delta(visible, "m_LightType", "m_InstanceId");
        uint32_t alignment{};
        const int stride = valueSize(visible, &alignment);
        const int arraySize = valueSize(array, &alignment);
        auto* setup = il.FindMethodWithParams(renderer, "SetupLights", 2, "ScriptableRenderContext", "RenderingData");
        if (!cam || !camMember || !light || !visibleMember || !length || !id || stride <= 0 || stride > 256 ||
            *id + sizeof(int) > static_cast<size_t>(stride) || *length != sizeof(void*) || arraySize <= 8 ||
            !setup || !IsType(il, methodReturn(setup), "System.Void")) return false;
        cameraOffset = *cam + *camMember;
        visibleArrayOffset = *light + *visibleMember;
        if (const auto additional = delta(lightData, "mainLightIndex", "additionalLightsCount"))
            additionalLightsCountOffset = *light + *additional;
        if (const auto support = delta(lightData, "mainLightIndex", "supportsLightLayers"))
            supportLayersOffset = *light + *support;
        visibleLightSize = stride;
        lightIdOffset = *id;
        const auto color = delta(visible, "m_LightType", "m_FinalColor");
        if (color && *color + sizeof(std::array<float,4>) <= static_cast<size_t>(stride)) finalColorOffset = color;
        arrayLengthOffset = *length;
        auto* address = *static_cast<void**>(setup);
        if (!address || hooks.acquire(hooks.context, address, reinterpret_cast<void*>(&SetupLightsDetour),
            reinterpret_cast<void**>(&originalSetupLights)) != GAKU_OK) return false;
        setupLightsTarget = address;
        auto* rendererSetup = il.FindMethodWithParams(renderer, "Setup", 2, "ScriptableRenderContext", "RenderingData");
        auto* rendererSetupAddress = rendererSetup && IsType(il, methodReturn(rendererSetup), "System.Void") ?
            *static_cast<void**>(rendererSetup) : nullptr;
        if (rendererSetupAddress && rendererSetupAddress != setupLightsTarget &&
            hooks.acquire(hooks.context, rendererSetupAddress, reinterpret_cast<void*>(&RendererSetupDetour),
                reinterpret_cast<void**>(&originalRendererSetup)) == GAKU_OK)
            rendererSetupTarget = rendererSetupAddress;

        auto* pipeline = il.FindClass("UnityEngine.Rendering.Universal", "UniversalRenderPipeline");
        auto* init = pipeline ? il.classGetMethod(pipeline, "InitializeRenderingData", 5) : nullptr;
        auto* initAddress = init && IsType(il, il.methodGetParam(init, 4), "UnityEngine.Rendering.Universal.RenderingData&") &&
            IsType(il, methodReturn(init), "System.Void") ? *static_cast<void**>(init) : nullptr;
        if (initAddress && hooks.acquire(hooks.context, initAddress, reinterpret_cast<void*>(&InitializeRenderingDataDetour),
            reinterpret_cast<void**>(&originalInitializeRenderingData)) == GAKU_OK)
            initializeRenderingDataTarget = initAddress;

        auto* geometry = il.FindClass("VL.Rendering", "VLDeferredPass");
        auto* deferred = il.FindClass("UnityEngine.Rendering.Universal.Internal", "DeferredLights");
        auto* filtering = il.FindClass("UnityEngine.Rendering", "FilteringSettings");
        const auto attach = [&](void* method, void* detour, void** trampoline) -> void* {
            auto* target = method && IsType(il, methodReturn(method), "System.Void") ?
                *static_cast<void**>(method) : nullptr;
            return target && hooks.acquire(hooks.context, target, detour, trampoline) == GAKU_OK ? target : nullptr;
        };
        auto nested = reinterpret_cast<void*(*)(void*,void**)>(GetProcAddress(assembly,"il2cpp_class_get_nested_types"));
        auto name = reinterpret_cast<const char*(*)(void*)>(GetProcAddress(assembly,"il2cpp_class_get_name"));
        boxedField = reinterpret_cast<decltype(boxedField)>(GetProcAddress(assembly,"il2cpp_field_get_value_object"));
        auto* feature = il.FindClass("Campus.Common","CampusActorRendererFeature");
        auto* shader = il.FindClass("UnityEngine","Shader");
        if (feature && nested && name && boxedField && il.objectGetClass && il.objectUnbox) {
            void* it = nullptr;
            while (auto* pass = nested(feature,&it)) {
                if (std::strcmp(name(pass),"CampusActorRenderPass")) continue;
                auto* execute = il.FindMethodWithParams(pass,"Execute",2,"ScriptableRenderContext","RenderingData");
                if (!execute || !IsType(il,il.methodGetParam(execute,1),"UnityEngine.Rendering.Universal.RenderingData&")) break;
                controllersField = field(pass,"_visibleActorControllers");
                auto stringField = [&](const char* key) -> void* {
                    auto* f = field(pass,key);
                    return f && IsType(il,fieldType(f),"System.String") ? f : nullptr;
                };
                keywordField = stringField("AdditionalActorLightsKeyword");
                cookieField = stringField("ActorLightCookieKeyword");
                keywordEnabled = il.FindMethodWithParams(shader,"IsKeywordEnabled",1,"System.String");
                auto* block = field(pass,"_constantData");
                auto* layout = il.FindClass("Campus.Rendering.Shaders","ShaderVariablesActorLighting");
                if (layout && block && typeClass(fieldType(block)) == layout) {
                    const int size = valueSize(layout,&alignment);
                    if (size > 0 && size <= 16384) {
                        constantField = block;
                        for (auto& part : actorParts) {
                            auto* member = field(layout,part.name);
                            auto* fixed = member ? typeClass(fieldType(member)) : nullptr;
                            if (!fixed || offset(member) < sizeof(void*)*2) continue;
                            const auto start = offset(member) - sizeof(void*)*2;
                            const int bytes = valueSize(fixed,&alignment);
                            if (bytes <= 0 || bytes%4 || bytes > size || start > size_t(size-bytes)) continue;
                            part.offset = start;
                            part.bytes = bytes;
                        }
                    }
                }
                actorPassTarget = attach(execute,reinterpret_cast<void*>(&ActorPassDetour),
                                         reinterpret_cast<void**>(&originalActorPass));
                break;
            }
        }
        auto* renderGeometry = geometry ?
            il.FindMethodWithParams(geometry, "RenderGeometry", 2, "ScriptableRenderContext", "RenderingData") : nullptr;
        renderGeometryTarget = attach(renderGeometry, reinterpret_cast<void*>(&RenderGeometryDetour),
                                      reinterpret_cast<void**>(&originalRenderGeometry));
        if (auto* settings = geometry ? field(geometry, "m_FilteringSettings") : nullptr; settings && filtering) {
            if (const auto mask = delta(filtering, "m_RenderQueueRange", "m_LayerMask"))
                geometryLayerMaskOffset = offset(settings) + *mask;
            if (const auto layers = delta(filtering, "m_RenderQueueRange", "m_RenderingLayerMask"))
                geometryRenderingLayersOffset = offset(settings) + *layers;
        }
        auto* execute = deferred ?
            il.FindMethodWithParams(deferred, "ExecuteDeferredPass", 2, "ScriptableRenderContext", "RenderingData") : nullptr;
        executeDeferredTarget = attach(execute, reinterpret_cast<void*>(&ExecuteDeferredDetour),
                                       reinterpret_cast<void**>(&originalExecuteDeferred));
        auto* spots = deferred ? il.FindMethodWithParams(deferred, "RenderStencilSpotLights", 4, "CommandBuffer", "RenderingData") : nullptr;
        if (spots && typeClass(il.methodGetParam(spots, 2)) == array &&
            IsType(il, il.methodGetParam(spots, 3), "System.Boolean")) {
            const auto stencilMember = [&](const char* name) -> std::optional<size_t> {
                auto* member = field(deferred, name);
                if (!member) return {};
                auto* type = il.typeGetName(const_cast<void*>(fieldType(member)));
                const bool understood = type && std::string_view(type).find("NativeArray<System.UInt16>") != std::string_view::npos;
                if (type && freeName) freeName(type);
                return understood ? std::optional<size_t>{offset(member)} : std::nullopt;
            };
            stencilListOffset = stencilMember("m_stencilVisLights");
            stencilOffsetsOffset = stencilMember("m_stencilVisLightOffsets");
            stencilSpotTarget = attach(spots, reinterpret_cast<void*>(&StencilSpotLightsDetour),
                                       reinterpret_cast<void**>(&originalStencilSpotLights));
        }

        auto* debug = il.FindClass("Campus.Live", "LiveRenderingDebugFeature");
        auto* update = debug ? il.classGetMethod(debug, "UpdateVisibleLights", 1) : nullptr;
        auto* pass = debug ? il.FindMethodWithParams(debug, "AddRenderPasses", 2, "ScriptableRenderer", "RenderingData") : nullptr;
        if (!update || !pass || typeClass(il.methodGetParam(update, 0)) != array ||
            !IsType(il, methodReturn(update), "System.Void") || !IsType(il, methodReturn(pass), "System.Void")) return true;
        auto* updateAddress = *static_cast<void**>(update);
        auto* passAddress = *static_cast<void**>(pass);
        if (updateAddress && passAddress && hooks.acquire(hooks.context, updateAddress,
            reinterpret_cast<void*>(&VisibleLightsDetour), reinterpret_cast<void**>(&originalVisibleLights)) == GAKU_OK) {
            updateVisibleTarget = updateAddress;
            if (hooks.acquire(hooks.context, passAddress, reinterpret_cast<void*>(&DebugPassDetour),
                reinterpret_cast<void**>(&originalDebugPass)) == GAKU_OK)
                debugPassTarget = passAddress;
        }
        return true;
    }
    uint32_t suppressedOtherLights{};
    void *spotEnabled{}, *spotIntensity{}, *spotColor{}, *spotRange{}, *spotAngle{}, *spotMask{},
         *spotGetEnabled{}, *spotSetEnabled{}, *spotRenderingLayerMask{}, *spotPosition{}, *spotRotation{};
    void *urpLightType{}, *urpLightLayerGetter{}, *urpShadowLayerGetter{};
    const char* status{"idle"};
    std::vector<Frame> samples;
    void *frameCount{}, *cameraDataType{}, *getCameraData{}, *cameraStack{}, *cameraTrigger{}, *cameraTransform{}, *globalInstance{}, *globalStack{};
    void* cameraRendererIndex{};
    void *actorType{}, *shadowType{}, *getVolumeComponent{}, *activeField{};
    void* depthType{};
    void (*writeField)(void*, void*, void*){};
    void *depthCamera{}, *depthLease{}, *depthRestoreSetter{}, *depthActiveLease{};
    void (*beforeStageVolume)(void*, uint32_t, void*){};
    void* beforeStageVolumeContext{};
    void (*afterActorPhysicsVolume)(void*,const ShotPhysicsSample&){};
    void* actorPhysicsContext{};
    void* physicsVolumeType{};
    std::array<void*,2> physicsVolumeFields{};
    bool depthLeaseActive{}, depthEnabled{true};
    float depthDistance{NAN}, depthOriginalValue{};
    float focusShift{}, spreadFactor{1.f}, spreadOriginal{};
    void *spreadLease{}, *spreadSetter{};
    uint64_t depthHookCalls{}, depthHookNanoseconds{};
    void *bokehType{}, *bokehField{}, *bokehLease{}, *bokehSetter{};
    int mediumBokeh{-1}, originalBokeh{};
    bool limitBokeh{}, bokehApplied{};
    const char* depthStatus{"waiting_for_volume_blend"};
    std::array<void*, depthParameters.size()> depthFields{};
    std::array<void*, 20> parameters{}, parameterClasses{}, parameterGetters{};
    void (*freeName)(void*){};
    void (*readField)(void*,void*,void*){};
    void* (*classOf)(void*){};
    const void* (*methodReturn)(const void*){};

    static void UpdateDetour(void* manager, void* stack, void* trigger, int32_t mask, const void* method) {
        auto* self = observer.load(std::memory_order_acquire);
        const bool onUnityThread = self && GetCurrentThreadId() == self->unityThread;
        const bool measure = onUnityThread && self->depthCamera;
        const auto begin = measure ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        if (onUnityThread) {
            self->RestoreDepthLease();
            if (self->beforeStageVolume && self->depthCamera && trigger) {
                auto& il = *self->bridge;
                auto* data = self->CameraData(self->depthCamera);
                auto* expected = data ? il.Invoke(self->cameraTrigger, data) : nullptr;
                if (!expected) expected = il.Invoke(self->cameraTransform, self->depthCamera);
                if (trigger == expected) self->beforeStageVolume(self->beforeStageVolumeContext, 2, self->depthCamera);
            }
        }
        const auto beforeOriginal = measure ? std::chrono::steady_clock::now() : begin;
        if (original) original(manager, stack, trigger, mask, method);
        const auto afterOriginal = measure ? std::chrono::steady_clock::now() : beforeOriginal;
        if (onUnityThread) {
            self->ApplyStageDepth(manager, stack, trigger);
            self->SampleActorPhysicsVolume(manager,stack,trigger);
            if (measure) {
                ++self->depthHookCalls;
                self->depthHookNanoseconds += std::chrono::duration_cast<std::chrono::nanoseconds>(
                    (beforeOriginal - begin) + (std::chrono::steady_clock::now() - afterOriginal)).count();
            }
            if (self->Recording()) self->AfterVolumeUpdate(manager, stack, trigger, mask);
        }
    }

    bool Resolve(UnityIl2CppBridge& il) {
        const auto assembly = GetModuleHandleW(L"GameAssembly.dll");
        if (!assembly) return false;
        const auto field = reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
        readField = reinterpret_cast<decltype(readField)>(GetProcAddress(assembly, "il2cpp_field_get_value"));
        classOf = reinterpret_cast<decltype(classOf)>(GetProcAddress(assembly, "il2cpp_object_get_class"));
        freeName = reinterpret_cast<decltype(freeName)>(GetProcAddress(assembly, "il2cpp_free"));
        methodReturn = reinterpret_cast<decltype(methodReturn)>(GetProcAddress(assembly, "il2cpp_method_get_return_type"));
        auto* manager = il.FindClass("UnityEngine.Rendering", "VolumeManager");
        auto* stack = il.FindClass("UnityEngine.Rendering", "VolumeStack");
        auto* volume = il.FindClass("UnityEngine.Rendering", "VolumeComponent");
        auto* actor = il.FindClass("VL.Rendering", "VLActorParameter");
        auto* shadow = il.FindClass("VL.Rendering", "VLActorShadow");
        auto* cameraData = il.FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData");
        auto* component = il.FindClass("UnityEngine", "Component");
        auto* time = il.FindClass("UnityEngine", "Time");
        if (!field || !readField || !classOf || !methodReturn || !manager || !stack || !volume ||
            !actor || !cameraData || !component || !time) return false;
        cameraRendererIndex = field(cameraData, "m_RendererIndex");
        frameCount = il.classGetMethod(time, "get_frameCount", 0);
        cameraDataType = il.typeGetObject(il.classGetType(cameraData));
        getCameraData = il.FindMethodWithParams(component, "GetComponent", 1, "System.Type");
        cameraStack = il.classGetMethod(cameraData, "get_volumeStack", 0);
        cameraTrigger = il.classGetMethod(cameraData, "get_volumeTrigger", 0);
        cameraTransform = il.classGetMethod(component, "get_transform", 0);
        globalInstance = il.classGetMethod(manager, "get_instance", 0);
        globalStack = il.classGetMethod(manager, "get_stack", 0);
        actorType = il.typeGetObject(il.classGetType(actor));
        shadowType = shadow ? il.typeGetObject(il.classGetType(shadow)) : nullptr;
        writeField = reinterpret_cast<decltype(writeField)>(GetProcAddress(assembly, "il2cpp_field_set_value"));
        auto* depth = il.FindClass("VL.Rendering", "VLDOF");
        auto* bokeh = il.FindClass("VL.Rendering", "VLDOFBokehQuality");
        auto* enumClass = il.FindClass("VL.Rendering", "DofBokehQualitySetting");
        if (field && bokeh && enumClass) {
            bokehType = il.typeGetObject(il.classGetType(bokeh));
            bokehField = field(bokeh, "bokehQuality");
            const auto readStatic = reinterpret_cast<void(*)(void*, void*)>(
                GetProcAddress(assembly, "il2cpp_field_static_get_value"));
            if (auto* medium = field(enumClass, "Medium"); medium && readStatic)
                readStatic(medium, &mediumBokeh);
        }
        depthType = depth ? il.typeGetObject(il.classGetType(depth)) : nullptr;
        for (size_t i = 0; i < depthParameters.size(); ++i)
            depthFields[i] = depth ? field(depth, depthParameters[i].name) : nullptr;
        getVolumeComponent = il.FindMethodWithParams(stack, "GetComponent", 1, "System.Type");
        activeField = field(volume, "active");
        auto* bloom = il.FindClass("VL.Rendering", "VLBloom");
        bloomType = bloom ? il.typeGetObject(il.classGetType(bloom)) : nullptr;
        auto* colorAdjustments = il.FindClass("UnityEngine.Rendering.Universal", "ColorAdjustments");
        colorAdjustmentsType = colorAdjustments ? il.typeGetObject(il.classGetType(colorAdjustments)) : nullptr;
        getCameraPostProcessing = il.classGetMethod(cameraData, "get_renderPostProcessing", 0);
        getFastRendering = il.classGetMethod(cameraData, "get_fastRendering", 0);
        parameters[13] = bloom ? field(bloom, "intensity") : nullptr;
        parameters[14] = bloom ? field(bloom, "threshold") : nullptr;
        parameters[15] = colorAdjustments ? field(colorAdjustments, "postExposure") : nullptr;
        parameters[16] = colorAdjustments ? field(colorAdjustments, "contrast") : nullptr;
        parameters[17] = colorAdjustments ? field(colorAdjustments, "saturation") : nullptr;
        parameters[18] = colorAdjustments ? field(colorAdjustments, "hueShift") : nullptr;
        parameters[19] = colorAdjustments ? field(colorAdjustments, "colorFilter") : nullptr;
        parameterClasses.fill(nullptr);
        parameterGetters.fill(nullptr);
        constexpr std::array names{"mainLightAngle","lightColor","shadeColorMultiply","rimColor",
            "additiveLightScale","giScale","shadeColorAdditive","rimAngle","rimPower"};
        for (size_t i = 0; i < names.size(); ++i) parameters[i] = field(actor, names[i]);
        constexpr std::array shadowNames{"lightDirectional", "shadowStrength", "useOffset", "directionalType"};
        for (size_t i = 0; i < shadowNames.size(); ++i)
            parameters[names.size() + i] = shadow ? field(shadow, shadowNames[i]) : nullptr;
        return frameCount && cameraDataType && getCameraData && cameraStack && globalInstance && globalStack &&
            actorType && getVolumeComponent && activeField && parameters[0] && parameters[1];
    }

    void ResolveSpotlights(UnityIl2CppBridge& il, int scene) {
        auto* lightClass = il.FindClass("UnityEngine", "Light");
        auto* transformClass = il.FindClass("UnityEngine", "Transform");
        if (!lightClass || !transformClass) return;
        auto* type = il.classGetMethod(lightClass, "get_type", 0);
        spotEnabled = il.classGetMethod(lightClass, "get_isActiveAndEnabled", 0);
        spotIntensity = il.classGetMethod(lightClass, "get_intensity", 0);
        spotColor = il.classGetMethod(lightClass, "get_color", 0);
        spotRange = il.classGetMethod(lightClass, "get_range", 0);
        spotAngle = il.classGetMethod(lightClass, "get_spotAngle", 0);
        spotMask = il.classGetMethod(lightClass, "get_cullingMask", 0);
        spotGetEnabled = il.classGetMethod(lightClass, "get_enabled", 0);
        spotSetEnabled = il.classGetMethod(lightClass, "set_enabled", 1);
        spotRenderingLayerMask = il.classGetMethod(lightClass, "get_renderingLayerMask", 0);
        auto* additional = il.FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalLightData");
        urpLightType = additional ? il.typeGetObject(il.classGetType(additional)) : nullptr;
        const auto uintLayerGetter = [&](const char* name) {
            auto* getter = additional ? il.classGetMethod(additional, name, 0) : nullptr;
            return getter && IsType(il, methodReturn(getter), "System.UInt32") ? getter : nullptr;
        };
        urpLightLayerGetter = uintLayerGetter("get_renderingLayers");
        urpShadowLayerGetter = uintLayerGetter("get_shadowRenderingLayers");
        spotPosition = il.classGetMethod(transformClass, "get_position", 0);
        spotRotation = il.classGetMethod(transformClass, "get_rotation", 0);
        bool includeInactive = true;
        void* args[]{il.typeGetObject(il.classGetType(lightClass)), &includeInactive};
        auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return;
        std::array<bool, 5> ambiguous{};
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        for (uintptr_t index = 0, count = il.arrayLength(list); index < count; ++index) {
            auto* value = objects[index];
            if (!value) continue;
            auto* go = il.Invoke(il.mComponentGetGo, value);
            if (!go || (scene && scene != il.ReadSceneHandle(go))) continue;
            using Runner = LiveBundleMountRunner;
            const auto name = Runner::ReadString(il.Invoke(il.mObjectGetName, go));
            for (size_t i = 0; i < fixtureCount; ++i) {
                const auto* expected = movementRootSpotlight && i == 3 ? L"Spot Light_S_01" : spotNames[i];
                if (ambiguous[i] || name != expected) continue;
                if (il.ReadValue<int>(type, value, -1) != (i == 4 ? 2 : 0)) continue;
                if (spotHandles[i]) {
                    il.gcFree(spotHandles[i]);
                    spotHandles[i] = nullptr;
                    ambiguous[i] = true;
                } else spotHandles[i] = il.gcNew(value, false);
            }
        }
        il.gcFree(pin);
    }

    int FixtureScene() const {
        if (!bridge || std::any_of(spotHandles.begin(), spotHandles.end(),
                                   [](void* handle) { return handle == nullptr; })) return 0;
        int scene = 0;
        for (auto* handle : spotHandles) {
            auto* light = bridge->gcTarget(handle);
            auto* go = light ? bridge->Invoke(bridge->mComponentGetGo, light) : nullptr;
            const int owner = go ? bridge->ReadSceneHandle(go) : 0;
            if (!owner || (scene && owner != scene)) return 0;
            scene = owner;
        }
        return scene;
    }

    bool IsolateFixtures(std::string_view mode, size_t fixture, const std::vector<int>& otherIds = {}) {
        if (!spotGetEnabled || !spotSetEnabled) return false;
        if (mode == "otherLightsOff") {
            if (!ScanOtherLights(FixtureScene(), true, otherIds)) return false;
            fixtureDeadline = GetTickCount64() + 8000;
            return true;
        }
        for (size_t i = 0; i < spotHandles.size(); ++i) {
            if (mode != "fiveLightsOff" && (i == fixture) == (mode == "only")) continue;
            auto* light = spotHandles[i] ? bridge->gcTarget(spotHandles[i]) : nullptr;
            if (!light) return false;
            fixtureEnabledLeases[i] = bridge->ReadBool(spotGetEnabled, light);
            bool disabled = false;
            void* args[]{&disabled};
            if (!bridge->InvokeSetter(spotSetEnabled, light, args) ||
                bridge->ReadBool(spotGetEnabled, light))
                return false;
        }
        fixtureDeadline = GetTickCount64() + 8000;
        return true;
    }

    bool ScanOtherLights(int scene, bool suppress, const std::vector<int>& selected = {},
                         bool includeNamed = false) {
        auto& il = *bridge;
        auto* klass = il.FindClass("UnityEngine", "Light");
        auto* type = klass ? il.classGetMethod(klass, "get_type", 0) : nullptr;
        auto* objectClass = il.FindClass("UnityEngine", "Object");
        auto* idMethod = objectClass ? il.classGetMethod(objectClass, "GetInstanceID", 0) : nullptr;
        auto* transformClass = il.FindClass("UnityEngine", "Transform");
        auto* parent = transformClass ? il.classGetMethod(transformClass, "get_parent", 0) : nullptr;
        if (!type || !idMethod || (!scene && (suppress || !includeNamed))) return false;
        auto* texture = il.FindClass("UnityEngine", "Texture");
        auto* cookie = il.classGetMethod(klass, "get_cookie", 0);
        auto* width = texture ? il.classGetMethod(texture, "get_width", 0) : nullptr;
        auto* height = texture ? il.classGetMethod(texture, "get_height", 0) : nullptr;
        bool inactive = false;
        void* findArgs[]{il.typeGetObject(il.classGetType(klass)), &inactive};
        auto* list = findArgs[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, findArgs) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return false;
        const auto recognized = [&](void* light) {
            return std::any_of(spotHandles.begin(), spotHandles.end(), [&](void* handle) {
                return il.gcTarget(handle) == light;
            });
        };
        bool ok = true;
        std::string inventory = "[";
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(list); i < count; ++i) {
            auto* light = objects[i];
            if (!light || (!includeNamed && recognized(light))) continue;
            const bool enabled = il.ReadBool(spotGetEnabled, light);
            if (!includeNamed && !enabled) continue;
            const int kind = il.ReadValue<int>(type, light, -1);
            if (kind < 0 || kind == 1) continue;
            auto* go = il.Invoke(il.mComponentGetGo, light);
            const int owner = go ? il.ReadSceneHandle(go) : 0;
            if (!owner || (scene && owner != scene)) continue;
            const int id = il.ReadValue<int>(idMethod, light);
            if (!id || (!selected.empty() && std::find(selected.begin(), selected.end(), id) == selected.end()))
                continue;
            std::string path;
            auto* transform = il.Invoke(cameraTransform, light);
            for (int depth = 0; transform && depth < 16; ++depth) {
                const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, transform));
                std::string ascii;
                for (auto ch : name) ascii += ch >= 32 && ch <= 126 && ch != L'"' && ch != L'\\' ?
                    static_cast<char>(ch) : '_';
                path = ascii + (path.empty() ? "" : "/" + path);
                transform = parent ? il.Invoke(parent, transform) : nullptr;
            }
            if (inventory.size() > 1) inventory += ',';
            inventory += R"({"id":)" + std::to_string(id) + R"(,"path":")" + path +
                R"(","type":)" + std::to_string(kind) + R"(,"intensity":)" +
                Number(il.ReadValue<float>(spotIntensity, light, NAN)) + R"(,"range":)" +
                Number(il.ReadValue<float>(spotRange, light, NAN)) + R"(,"renderingLayerMask":)" +
                std::to_string(il.ReadValue<uint32_t>(spotRenderingLayerMask, light));
            if (includeNamed) {
                void* typeArgs[]{urpLightType};
                auto* additional = urpLightType ? il.Invoke(getCameraData, light, typeArgs) : nullptr;
                inventory += R"(,"urpLightLayers":)" + (additional && urpLightLayerGetter ?
                    std::to_string(il.ReadValue<uint32_t>(urpLightLayerGetter, additional)) : "null");
                inventory += R"(,"cullingMask":)" + (spotMask ?
                    std::to_string(il.ReadValue<int>(spotMask, light)) : "null");
                inventory += R"(,"scene":)" + std::to_string(owner) +
                    R"(,"enabled":)" + (enabled ? "true" : "false") +
                    R"(,"angle":)" + Number(il.ReadValue<float>(spotAngle, light, NAN)) +
                    R"(,"color":)" + Array(il.ReadValue<std::array<float, 4>>(spotColor, light, {}));
            }
            if (includeNamed && path == "RealLight/Spot Light_G") {
                struct BakingOutput {
                    int probeOcclusionIndex{-1}, occlusionMaskChannel{-1}, bakeType{-1}, mixedMode{-1};
                    bool baked{};
                };
                auto* baking = il.classGetMethod(klass, "get_bakingOutput", 0);
                const auto output = il.ReadValue<BakingOutput>(baking, light, {});
                inventory += R"(,"bakingOutput":{"bakeType":)" + std::to_string(output.bakeType) +
                    R"(,"mixedMode":)" + std::to_string(output.mixedMode) +
                    R"(,"probeOcclusionIndex":)" + std::to_string(output.probeOcclusionIndex) +
                    R"(,"occlusionMaskChannel":)" + std::to_string(output.occlusionMaskChannel) +
                    R"(,"baked":)" + (output.baked ? "true" : "false") + "}";
                auto* shadows = il.classGetMethod(klass, "get_shadows", 0);
                auto* strength = il.classGetMethod(klass, "get_shadowStrength", 0);
                inventory += R"(,"shadows":)" + std::to_string(il.ReadValue<int>(shadows, light, -1)) +
                    R"(,"shadowStrength":)" + Number(il.ReadValue<float>(strength, light, NAN));
            }
            if (includeNamed || path == "Gobo/Gobo_02/Spot Light") {
                const auto position = il.ReadValue<std::array<float, 3>>(
                    spotPosition, il.Invoke(cameraTransform, light), {NAN, NAN, NAN});
                inventory += R"(,"worldPosition":)" + Array(position) + R"(,"worldRotation":)" +
                    Array(il.ReadValue<Rotation>(spotRotation, il.Invoke(cameraTransform, light), {NAN, NAN, NAN, NAN}));
                auto* map = il.Invoke(cookie, light);
                if (!cookie || !map) inventory += R"(,"cookie":null)";
                else {
                    const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, map));
                    std::string ascii;
                    for (auto ch : name) ascii += ch >= 32 && ch <= 126 && ch != L'"' && ch != L'\\' ?
                        static_cast<char>(ch) : '_';
                    inventory += R"(,"cookie":{"name":")" + ascii +
                        R"(","width":)" + std::to_string(il.ReadValue<int>(width, map)) +
                        R"(,"height":)" + std::to_string(il.ReadValue<int>(height, map)) + "}";
                }
            }
            inventory += "}";
            if (!suppress || !enabled) continue;
            auto* handle = il.gcNew(light, false);
            if (!handle) { ok = false; break; }
            otherLightLeases.push_back(handle);
            bool disabled = false;
            void* args[]{&disabled};
            if (!il.InvokeSetter(spotSetEnabled, light, args) || il.ReadBool(spotGetEnabled, light)) {
                ok = false;
                break;
            }
        }
        il.gcFree(pin);
        otherLightsInventory = inventory + "]";
        suppressedOtherLights = static_cast<uint32_t>(otherLightLeases.size());
        return ok && (!suppress || (suppressedOtherLights > 0 &&
                      (selected.empty() || suppressedOtherLights == selected.size())));
    }

    void RestoreFixtures() {
        if (bridge) {
            for (auto* handle : bloomLeases) {
                if (auto* bloom = bridge->gcTarget(handle)) {
                    bool active = true;
                    writeField(bloom, activeField, &active);
                }
                bridge->gcFree(handle);
            }
        }
        bloomLeases.clear();
        suppressBloom = false;
        for (size_t i = 0; i < fixtureEnabledLeases.size(); ++i) {
            auto& value = fixtureEnabledLeases[i];
            auto* light = bridge && spotHandles[i] ? bridge->gcTarget(spotHandles[i]) : nullptr;
            if (value && light && !bridge->ReadBool(spotGetEnabled, light)) {
                void* args[]{&*value};
                bridge->InvokeSetter(spotSetEnabled, light, args);
            }
            value.reset();
        }
        if (bridge) {
            bool enabled = true;
            void* args[]{&enabled};
            for (auto* handle : otherLightLeases) {
                auto* light = bridge->gcTarget(handle);
                if (light && !bridge->ReadBool(spotGetEnabled, light))
                    bridge->InvokeSetter(spotSetEnabled, light, args);
                bridge->gcFree(handle);
            }
        }
        otherLightLeases.clear();
        fixtureDeadline = 0;
    }

    static std::string DiagnosticObjectName(UnityIl2CppBridge& il, void* object) {
        std::string ascii;
        if (object) {
            for (auto ch : LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, object)))
                ascii += ch >= 32 && ch <= 126 && ch != L'"' && ch != L'\\' ? static_cast<char>(ch) : '_';
        }
        return ascii;
    }

    static std::string CaptureRendererMaterials(UnityIl2CppBridge& il, void* renderer, void* component) {
        auto* materialClass = il.FindClass("UnityEngine", "Material");
        auto* getMaterials = il.classGetMethod(renderer, "get_sharedMaterials", 0);
        if (!materialClass || !getMaterials) return "[]";
        auto* getShader = il.classGetMethod(materialClass, "get_shader", 0);
        auto* getKeywords = il.classGetMethod(materialClass, "get_shaderKeywords", 0);
        auto* hasProperty = il.FindMethodWithParams(materialClass, "HasProperty", 1, "String");
        auto* getColor = il.FindMethodWithParams(materialClass, "GetColor", 1, "String");
        auto* getFloat = il.FindMethodWithParams(materialClass, "GetFloat", 1, "String");
        auto* materials = il.Invoke(getMaterials, component);
        auto* pin = materials ? il.gcNew(materials, true) : nullptr;
        if (!pin) return "[]";
        std::string result = "[";
        auto** entries = reinterpret_cast<void**>(static_cast<char*>(materials) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(materials); i < count && i < 32; ++i) {
            auto* material = entries[i];
            if (!material) continue;
            if (result.size() > 1) result += ',';
            result += R"({"name":")" + DiagnosticObjectName(il, material) +
                R"(","shader":")" + DiagnosticObjectName(il, il.Invoke(getShader, material)) + R"(","keywords":[)";
            auto* keywords = il.Invoke(getKeywords, material);
            auto* keywordPin = keywords ? il.gcNew(keywords, true) : nullptr;
            if (keywordPin) {
                auto** rows = reinterpret_cast<void**>(static_cast<char*>(keywords) + 32);
                for (uintptr_t k = 0, size = il.arrayLength(keywords); k < size && k < 64; ++k) {
                    if (k) result += ',';
                    result += '"';
                    for (auto ch : LiveBundleMountRunner::ReadString(rows[k]))
                        result += ch >= 32 && ch <= 126 && ch != L'"' && ch != L'\\' ? static_cast<char>(ch) : '_';
                    result += '"';
                }
                il.gcFree(keywordPin);
            }
            result += R"(],"properties":{)";
            bool first = true;
            for (const char* name : {"_BaseColor", "_Color", "_EmissionColor", "_EmissionAlbedoScale",
                                     "_ReceiveShadows", "_SpecularHighlights", "_Metallic", "_Smoothness"}) {
                void* args[]{hasProperty ? il.stringNew(name) : nullptr};
                if (!args[0] || !il.ReadValue<bool>(hasProperty, material, false, args)) continue;
                if (!first) result += ',';
                first = false;
                result += std::string("\"") + name + "\":";
                if (std::string_view(name).ends_with("Color"))
                    result += getColor ? Array(il.ReadValue<std::array<float, 4>>(getColor, material, {NAN,NAN,NAN,NAN}, args)) : "null";
                else
                    result += getFloat ? Number(il.ReadValue<float>(getFloat, material, NAN, args)) : "null";
            }
            result += "}}";
        }
        il.gcFree(pin);
        return result + "]";
    }

    static std::string CaptureReceiverLayers(UnityIl2CppBridge& il) {
        auto* renderer = il.FindClass("UnityEngine", "Renderer");
        auto* goClass = il.FindClass("UnityEngine", "GameObject");
        if (!renderer || !goClass) return "[]";
        auto* getMask = il.classGetMethod(renderer, "get_renderingLayerMask", 0);
        auto* getLayer = il.classGetMethod(goClass, "get_layer", 0);
        auto* object = il.FindClass("UnityEngine", "Object");
        auto* getId = object ? il.classGetMethod(object, "GetInstanceID", 0) : nullptr;
        if (!getMask || !getLayer || !getId) return "[]";
        bool includeInactive = false;
        void* args[]{il.typeGetObject(il.classGetType(renderer)), &includeInactive};
        auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return "[]";
        constexpr std::array<std::pair<std::wstring_view, const char*>, 7> parts{{
            {L"Geo_Body", "Geo_Body"}, {L"Geo_Hair", "Geo_Hair"},
            {L"VLSkinningRenderer", "VLSkinningRenderer"}, {L"Geo_Eye", "Geo_Eye"},
            {L"Geo_Mouth", "Geo_Mouth"}, {L"Geo_HairProp", "Geo_HairProp"},
            {L"Geo_gondora0", "Geo_gondora0"}}};
        std::string result = "[";
        size_t reported = 0;
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(list); i < count && reported < 64; ++i) {
            auto* component = objects[i];
            auto* go = component ? il.Invoke(il.mComponentGetGo, component) : nullptr;
            if (!go) continue;
            const auto name = LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go));
            const auto part = std::find_if(parts.begin(), parts.end(),
                                           [&](const auto& entry) { return entry.first == name; });
            if (part == parts.end()) continue;
            if (reported++) result += ',';
            result += std::string(R"({"part":")") + part->second +
                R"(","scene":)" + std::to_string(il.ReadSceneHandle(go)) +
                R"(,"instanceId":)" + std::to_string(il.ReadValue<int>(getId, component)) +
                R"(,"layer":)" + std::to_string(il.ReadValue<int>(getLayer, go)) +
                R"(,"renderingLayerMask":)" + std::to_string(il.ReadValue<uint32_t>(getMask, component));
            if (name == L"Geo_gondora0" || name == L"Geo_Hair" || name == L"Geo_HairProp") {
                auto* lightmap = il.classGetMethod(renderer, "get_lightmapIndex", 0);
                auto* realtime = il.classGetMethod(renderer, "get_realtimeLightmapIndex", 0);
                auto* block = il.classGetMethod(renderer, "HasPropertyBlock", 0);
                auto* lightProbes = il.classGetMethod(renderer, "get_lightProbeUsage", 0);
                auto* reflectionProbes = il.classGetMethod(renderer, "get_reflectionProbeUsage", 0);
                result += R"(,"lightmapIndex":)" + std::to_string(il.ReadValue<int>(lightmap, component, -2)) +
                    R"(,"realtimeLightmapIndex":)" + std::to_string(il.ReadValue<int>(realtime, component, -2)) +
                    R"(,"hasPropertyBlock":)" + (block ? (il.ReadBool(block, component) ? "true" : "false") : "null") +
                    R"(,"lightProbeUsage":)" + std::to_string(il.ReadValue<int>(lightProbes, component, -1)) +
                    R"(,"reflectionProbeUsage":)" + std::to_string(il.ReadValue<int>(reflectionProbes, component, -1)) +
                    R"(,"materials":)" + CaptureRendererMaterials(il, renderer, component);
            }
            result += "}";
        }
        il.gcFree(pin);
        return result + "]";
    }

    bool Install(UnityIl2CppBridge& il, const GakuHostApi& host) {
        if (target) return true;
        auto* manager = il.FindClass("UnityEngine.Rendering", "VolumeManager");
        auto* method = il.FindMethodWithParams(manager, "Update", 3, "VolumeStack", "Transform");
        if (!method || !il.methodGetParam || !il.typeGetName) return false;
        if (!IsType(il, il.methodGetParam(method, 0), "UnityEngine.Rendering.VolumeStack") ||
            !IsType(il, il.methodGetParam(method, 1), "UnityEngine.Transform") ||
            !IsType(il, il.methodGetParam(method, 2), "UnityEngine.LayerMask") ||
            !IsType(il, methodReturn(method), "System.Void")) return false;
        auto* address = *static_cast<void**>(method);
        if (!address || !host.queryService || host.queryService(host.hostContext, GAKU_SERVICE_HOOKS,
            1, sizeof(hooks), &hooks) != GAKU_OK || !hooks.acquire || !hooks.release) return false;
        if (hooks.acquire(hooks.context, address, reinterpret_cast<void*>(&UpdateDetour),
            reinterpret_cast<void**>(&original)) != GAKU_OK) return false;
        target = address;
        return true;
    }

    bool IsType(UnityIl2CppBridge& il, const void* type, std::string_view expected) {
        auto* name = type ? il.typeGetName(const_cast<void*>(type)) : nullptr;
        const bool matches = name && name == expected;
        if (name && freeName) freeName(name);
        return matches;
    }

    template<class T>
    T ReadParameter(UnityIl2CppBridge& il, void* actor, size_t index, const char* type, T fallback) {
        void* parameter = nullptr;
        if (parameters[index]) readField(actor, parameters[index], &parameter);
        if (!parameter) return fallback;
        auto* klass = classOf(parameter);
        if (klass != parameterClasses[index]) {
            auto* getter = klass ? il.classGetMethod(klass, "get_value", 0) : nullptr;
            parameterClasses[index] = klass;
            parameterGetters[index] = getter && IsType(il, methodReturn(getter), type) ? getter : nullptr;
        }
        return il.ReadValue<T>(parameterGetters[index], parameter, fallback);
    }

    ActorLight SampleStack(void* stack) {
        ActorLight sample;
        if (!stack || !bridge) return sample;
        auto& il = *bridge;
        void* type[]{actorType};
        auto* actor = il.Invoke(getVolumeComponent, stack, type);
        if (!actor) return sample;
        readField(actor, activeField, &sample.active);
        sample.angle = ReadParameter(il, actor, 0, "UnityEngine.Vector2", sample.angle);
        sample.color = ReadParameter(il, actor, 1, "UnityEngine.Color", sample.color);
        sample.shade = ReadParameter(il, actor, 2, "UnityEngine.Color", sample.shade);
        sample.rim = ReadParameter(il, actor, 3, "UnityEngine.Color", sample.rim);
        sample.additional = ReadParameter(il, actor, 4, "System.Single", NAN);
        sample.gi = ReadParameter(il, actor, 5, "System.Single", NAN);
        sample.fill = ReadParameter(il, actor, 6, "UnityEngine.Color", sample.fill);
        sample.rimAngle = ReadParameter(il, actor, 7, "UnityEngine.Vector2", sample.rimAngle);
        sample.rimPower = ReadParameter(il, actor, 8, "System.Single", NAN);
        sample.available = std::isfinite(sample.angle[0]) && std::isfinite(sample.color[0]);
        return sample;
    }

    void* CameraData(void* camera) {
        if (!camera) return nullptr;
        void* type[]{cameraDataType};
        return bridge->Invoke(getCameraData, camera, type);
    }

    ActorShadow SampleShadow(void* stack) {
        ActorShadow sample;
        if (!shadowType) return sample;
        auto& il = *bridge;
        void* args[]{shadowType};
        auto* shadow = il.Invoke(getVolumeComponent, stack, args);
        if (!shadow) return sample;
        readField(shadow, activeField, &sample.active);
        sample.direction = ReadParameter(il, shadow, 9, "UnityEngine.Vector2", sample.direction);
        sample.strength = ReadParameter(il, shadow, 10, "System.Single", NAN);
        sample.offset = ReadParameter(il, shadow, 11, "System.Single", NAN);
        sample.mode = ReadParameter(il, shadow, 12, "System.Int32", -1);
        return sample;
    }

    void RestoreDepthLease() {
        if (!bridge) return;
        auto& il = *bridge;
        if (spreadLease) {
            if (auto* value = il.gcTarget(spreadLease)) {
                void* args[]{&spreadOriginal};
                il.InvokeSetter(spreadSetter,value,args);
            }
            il.gcFree(spreadLease);
            spreadLease = spreadSetter = nullptr;
        }
        if (depthLease) {
            if (auto* value = il.gcTarget(depthLease)) {
                void* args[]{&depthOriginalValue};
                il.InvokeSetter(depthRestoreSetter, value, args);
            }
            il.gcFree(depthLease);
            depthLease = depthRestoreSetter = nullptr;
        }
        if (bokehLease) {
            if (auto* parameter = il.gcTarget(bokehLease)) {
                void* args[]{&originalBokeh};
                il.InvokeSetter(bokehSetter, parameter, args);
            }
            il.gcFree(bokehLease);
            bokehLease = bokehSetter = nullptr;
        }
        if (depthActiveLease) {
            if (auto* depth = il.gcTarget(depthActiveLease)) writeField(depth, activeField, &depthLeaseActive);
            il.gcFree(depthActiveLease);
            depthActiveLease = nullptr;
        }
    }

    bool OverrideDepthValue(UnityIl2CppBridge& il, void* parameter, float desired, bool spread = false) {
        if (!parameter) return false;
        auto* type = classOf(parameter);
        auto* get = il.classGetMethod(type, "get_value", 0);
        auto* set = il.classGetMethod(type, "set_value", 1);
        const float original = il.ReadValue<float>(get, parameter, NAN);
        if (!set || !std::isfinite(original)) return false;
        if (std::abs(original - desired) < 0.001f) return true;
        auto& pin = spread ? spreadLease : depthLease;
        if (pin || !(pin = il.gcNew(parameter,false))) return false;
        (spread ? spreadSetter : depthRestoreSetter) = set;
        (spread ? spreadOriginal : depthOriginalValue) = original;
        void* args[]{&desired};
        return il.InvokeSetter(set, parameter, args) &&
            std::abs(il.ReadValue<float>(get, parameter, NAN) - desired) < 0.001f;
    }

    void ApplyBokehBudget(UnityIl2CppBridge& il, void* stack) {
        bokehApplied = false;
        if (!limitBokeh || !bokehType || !bokehField || mediumBokeh < 0) return;
        void* args[]{bokehType};
        auto* volume = il.Invoke(getVolumeComponent, stack, args);
        void* parameter{};
        if (volume) readField(volume, bokehField, &parameter);
        if (!parameter) return;
        auto* klass = classOf(parameter);
        auto* set = il.classGetMethod(klass, "set_value", 1);
        const auto quality = il.ReadValue<int>(il.classGetMethod(klass, "get_value", 0), parameter, -1);
        if (!set || quality <= mediumBokeh) return;
        auto* handle = il.gcNew(parameter, false);
        if (!handle) return;
        void* value[]{&mediumBokeh};
        if (il.InvokeSetter(set, parameter, value)) {
            bokehLease = handle;
            bokehSetter = set;
            originalBokeh = quality;
            bokehApplied = true;
        } else il.gcFree(handle);
    }

    void SampleActorPhysicsVolume(void* manager,void* stack,void* trigger) {
        if (!afterActorPhysicsVolume || !depthCamera || !stack) return;
        auto& il=*bridge;
        auto* data=CameraData(depthCamera);
        if(!data) return;
        auto* own=il.Invoke(cameraStack,data);
        auto* expected=il.Invoke(cameraTrigger,data);
        if(!expected) expected=il.Invoke(cameraTransform,depthCamera);
        if(trigger && trigger!=expected) return;
        if(stack!=own && (!trigger || stack!=il.Invoke(globalStack,manager))) return;
        ShotPhysicsSample sample;
        void* args[]{physicsVolumeType};
        auto* profile=physicsVolumeType ? il.Invoke(getVolumeComponent,stack,args) : nullptr;
        bool active=false;
        if(profile) readField(profile,activeField,&active);
        if(active) for(unsigned i=0;i<physicsVolumeFields.size();++i){
            void* p=nullptr;
            if(physicsVolumeFields[i]) readField(profile,physicsVolumeFields[i],&p);
            auto* cls=p ? classOf(p) : nullptr;
            if(!cls) continue;
            auto* state=il.classGetMethod(cls,"get_overrideState",0);
            auto* value=il.classGetMethod(cls,"get_value",0);
            if(!state || !value || !IsType(il,methodReturn(state),"System.Boolean") ||
               !IsType(il,methodReturn(value),"System.Single") || !il.ReadValue<bool>(state,p,false)) continue;
            auto v=il.ReadValue<float>(value,p,NAN);
            if(std::isfinite(v)){sample.values[i]=v;sample.mask|=1u<<i;}
        }
        afterActorPhysicsVolume(actorPhysicsContext,sample);
    }

    void ApplyStageDepth(void* manager, void* stack, void* trigger) {
        if (!depthCamera || !stack || !depthType) return;
        auto& il = *bridge;
        auto* data = CameraData(depthCamera);
        if (!data) return;
        auto* own = il.Invoke(cameraStack, data);
        auto* expectedTrigger = il.Invoke(cameraTrigger, data);
        if (!expectedTrigger) expectedTrigger = il.Invoke(cameraTransform, depthCamera);
        if (trigger && trigger != expectedTrigger) return;
        if (stack != own && (!trigger || stack != il.Invoke(globalStack, manager))) return;
        void* args[]{depthType};
        auto* depth = il.Invoke(getVolumeComponent, stack, args);
        if (!depth) { depthStatus = "render_stack_dof_missing"; return; }
        bool active = false;
        readField(depth, activeField, &active);
        if (!depthEnabled) {
            if (active && writeField) {
                depthActiveLease = il.gcNew(depth, false);
                if (depthActiveLease) {
                    depthLeaseActive = active;
                    bool disabled = false;
                    writeField(depth, activeField, &disabled);
                    readField(depth, activeField, &active);
                }
            }
            // Some renderer paths consult the sampled radius directly.
            void* spread = nullptr;
            if (depthFields[3]) readField(depth, depthFields[3], &spread);
            const bool spreadDisabled = OverrideDepthValue(il, spread, 0.f);
            depthStatus = !active && spreadDisabled ? "render_stack_dof_disabled" : "render_stack_disable_unconfirmed";
            return;
        }
        if (!active || !depthFields[0]) { depthStatus = "render_stack_dof_inactive"; return; }
        ApplyBokehBudget(il, stack);
        // Only the current Stage output stack, after native volume blending.
        if (spreadFactor != 1.f && depthFields[3]) {
            void* spread{};
            readField(depth,depthFields[3],&spread);
            if (spread) {
                const float radius=il.ReadValue<float>(il.classGetMethod(classOf(spread),"get_value",0),spread,NAN);
                if (std::isfinite(radius) && radius>0.f)
                    OverrideDepthValue(il,spread,radius*spreadFactor,true);
            }
        }
        void* focal = nullptr;
        readField(depth, depthFields[0], &focal);
        if (!focal) { depthStatus = "render_stack_focal_point_missing"; return; }
        if (!std::isfinite(depthDistance)) {
            auto* type = classOf(focal);
            const bool overridden = il.ReadBool(il.classGetMethod(type, "get_overrideState", 0), focal);
            if (overridden && focusShift != 0.f) {
                float source=il.ReadValue<float>(il.classGetMethod(type,"get_value",0),focal,NAN);
                if (std::isfinite(source) && source>0.f) {
                    depthStatus=OverrideDepthValue(il,focal,std::max(.051f,source+focusShift)) ?
                        "render_stack_shifted_focus" : "render_stack_write_unconfirmed";
                    return;
                }
            }
            depthStatus = overridden ? "render_stack_authored_focus" : "render_stack_missing_target";
            return;
        }
        depthStatus = OverrideDepthValue(il, focal, depthDistance) ?
            "render_stack_target_focus" : "render_stack_write_unconfirmed";
    }

    DepthOfField SampleDepth(UnityIl2CppBridge& il, void* stack) {
        DepthOfField result;
        if (!depthType) return result;
        void* args[]{depthType};
        auto* depth = il.Invoke(getVolumeComponent, stack, args);
        if (!depth) return result;
        result.available = true;
        readField(depth, activeField, &result.active);
        for (size_t i = 0; i < result.parameters.size(); ++i) {
            void* parameter = nullptr;
            if (depthFields[i]) readField(depth, depthFields[i], &parameter);
            if (!parameter) continue;
            auto* type = classOf(parameter);
            auto* getter = il.classGetMethod(type, "get_value", 0);
            if (!getter) continue;
            auto& value = result.parameters[i];
            value.present = true;
            value.overridden = il.ReadBool(il.classGetMethod(type, "get_overrideState", 0), parameter);
            switch (depthParameters[i].type) {
                case DepthValueType::Float: value.value = il.ReadValue<float>(getter, parameter, NAN); break;
                case DepthValueType::Integer: value.value = static_cast<float>(il.ReadValue<int>(getter, parameter, -1)); break;
                case DepthValueType::Boolean: value.value = il.ReadBool(getter, parameter) ? 1.f : 0.f; break;
            }
        }
        return result;
    }

    void AfterVolumeUpdate(void* manager, void* stack, void* trigger, int32_t mask) {
        if (!stack) return;
        auto& il = *bridge;
        const int frameIndex = il.ReadValue<int>(frameCount, nullptr, -1);
        if (frameIndex < 0) return;
        auto* camera = nativeCapture ? il.gcTarget(nativeCameraHandle) : renderCamera;
        if (!camera || (!nativeCapture && (samples.empty() || frameIndex != currentFrame))) return;
        if (nativeCapture && camera != il.Invoke(il.mCameraMain, nullptr)) {
            Stop();
            return;
        }
        auto* data = CameraData(camera);
        auto* own = data ? il.Invoke(cameraStack, data) : nullptr;
        if (stack != own) {
            auto* expectedTrigger = data ? il.Invoke(cameraTrigger, data) : nullptr;
            if (!expectedTrigger) expectedTrigger = il.Invoke(cameraTransform, camera);
            if (!trigger || trigger != expectedTrigger || stack != il.Invoke(globalStack, manager)) return;
            if (frameIndex == currentFrame && !samples.empty() &&
                samples.back().afterSource == std::string_view("camera_stack")) return;
        }
        if (nativeCapture && frameIndex != currentFrame) {
            Clock clock{};
            if (nativeDirectorHandle && nativeDirectorTime)
                clock.stage = il.ReadValue<double>(nativeDirectorTime, il.gcTarget(nativeDirectorHandle), -1.);
            if (!BeginSample(frameIndex, -1, clock, {})) return;
        }
        auto& frame = samples.back();
        if (fixtureCount > 3 && sampledCameraPipeline == "null" && data && cameraRendererIndex) {
            if (auto* fast = il.classGetMethod(classOf(data), "get_fastRendering", 0))
                cameraFastRendering = il.ReadBool(fast, data);
            int index = -2;
            readField(data, cameraRendererIndex, &index);
            auto* getRenderer = il.classGetMethod(classOf(data), "get_scriptableRenderer", 0);
            auto* renderer = il.Invoke(getRenderer, data);
            auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
            auto className = reinterpret_cast<const char*(*)(void*)>(GetProcAddress(assembly, "il2cpp_class_get_name"));
            const auto* name = renderer && className ? className(classOf(renderer)) : nullptr;
            auto* graphicsSettings = il.FindClass("UnityEngine.Rendering", "GraphicsSettings");
            auto* pipelineClass = il.FindClass("UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset");
            auto* current = graphicsSettings ? il.classGetMethod(graphicsSettings, "get_currentRenderPipeline", 0) : nullptr;
            auto* pipeline = current ? il.Invoke(current, nullptr) : nullptr;
            auto* supportsLayers = pipeline && classOf(pipeline) == pipelineClass ?
                il.classGetMethod(pipelineClass, "get_supportsLightLayers", 0) : nullptr;
            auto* objectClass = il.FindClass("UnityEngine", "Object");
            auto* instanceId = objectClass ? il.classGetMethod(objectClass, "GetInstanceID", 0) : nullptr;
            auto* additionalShadows = supportsLayers ?
                il.classGetMethod(pipelineClass, "get_supportsAdditionalLightShadows", 0) : nullptr;
            auto* shader = il.FindClass("UnityEngine", "Shader");
            auto* keywordEnabled = shader ? il.FindMethodWithParams(shader, "IsKeywordEnabled", 1, "String") : nullptr;
            std::string keywords = "{";
            for (const char* keyword : {"_ADDITIONAL_LIGHTS", "_ADDITIONAL_LIGHTS_VERTEX", "_LIGHT_LAYERS",
                                        "_ADDITIONAL_LIGHT_SHADOWS", "LIGHTMAP_ON", "SHADOWS_SHADOWMASK",
                                        "_FORWARD_PLUS", "_CLUSTER_LIGHT_LOOP"}) {
                if (keywords.size() > 1) keywords += ',';
                void* args[]{keywordEnabled ? il.stringNew(keyword) : nullptr};
                keywords += std::string("\"") + keyword + "\":" +
                    (args[0] ? (il.ReadValue<bool>(keywordEnabled, nullptr, false, args) ? "true" : "false") : "null");
            }
            sampledCameraPipeline = R"({"rendererIndex":)" + std::to_string(index) +
                R"(,"rendererType":")" + (name ? name : "") + R"(")" +
                R"(,"assetInstanceId":)" + (pipeline && instanceId ?
                    std::to_string(il.ReadValue<int>(instanceId, pipeline)) : "null") +
                R"(,"supportsLightLayers":)" + (supportsLayers ?
                    (il.ReadBool(supportsLayers, pipeline) ? "true" : "false") : "null") +
                R"(,"supportsAdditionalLightShadows":)" + (additionalShadows ?
                    (il.ReadBool(additionalShadows, pipeline) ? "true" : "false") : "null") +
                R"(,"globalKeywordsAtVolumeUpdate":)" + keywords + "}}";
        }
        if (data && getCameraPostProcessing)
            frame.cameraPostProcessing = il.ReadBool(getCameraPostProcessing, data);
        if (data && getFastRendering)
            frame.fastRendering = il.ReadBool(getFastRendering, data);
        if (colorAdjustmentsType) {
            void* args[]{colorAdjustmentsType};
            if (auto* color = il.Invoke(getVolumeComponent, stack, args)) {
                bool active = false;
                readField(color, activeField, &active);
                frame.colorAdjustmentsAfterBlend = active;
                frame.postExposure = ReadParameter(il, color, 15, "System.Single", NAN);
                frame.postContrast = ReadParameter(il, color, 16, "System.Single", NAN);
                frame.postSaturation = ReadParameter(il, color, 17, "System.Single", NAN);
                frame.postHueShift = ReadParameter(il, color, 18, "System.Single", NAN);
                frame.postColorFilter = ReadParameter(il, color, 19, "UnityEngine.Color", frame.postColorFilter);
            }
        }
        if (bloomType) {
            void* args[]{bloomType};
            if (auto* bloom = il.Invoke(getVolumeComponent, stack, args)) {
                bloomObserved = true;
                readField(bloom, activeField, &bloomActive);
                frame.bloomAfterBlend = bloomActive;
                frame.bloomIntensity = ReadParameter(il, bloom, 13, "System.Single", NAN);
                frame.bloomThreshold = ReadParameter(il, bloom, 14, "System.Single", NAN);
                if (suppressBloom && bloomActive) {
                    const auto tracked = std::any_of(bloomLeases.begin(), bloomLeases.end(),
                        [&](void* handle) { return il.gcTarget(handle) == bloom; });
                    if (!tracked && bloomLeases.size() < 8) {
                        if (auto* handle = il.gcNew(bloom, false)) bloomLeases.push_back(handle);
                    }
                    if (tracked || (!bloomLeases.empty() && il.gcTarget(bloomLeases.back()) == bloom)) {
                        bool active = false;
                        writeField(bloom, activeField, &active);
                    }
                }
            }
        }
        frame.shadowAfterBlend = SampleShadow(stack);
        frame.depthAfterBlend = SampleDepth(il, stack);
        if (watchSpotlights) frame.spotsAfterBlend = ReadSpotlights(il);
        frame.volumeMask = mask;
        const auto values = SampleStack(stack);
        if (values.available) {
            if (!frame.afterBlend.available) ++blendHits;
            frame.afterBlend = values;
            frame.afterSource = stack == own ? "camera_stack" : "global_stack";
        }
        ++frame.updates;
    }

    static std::string Number(double n) { return std::isfinite(n) ? std::to_string(n) : "null"; }
    template<size_t N>
    static std::string Array(const std::array<float,N>& v) {
        std::string out = "[";
        for (size_t i=0; i<v.size(); ++i) {
            if (i) out += ',';
            out += Number(v[i]);
        }
        return out + "]";
    }
    static std::string ShadowJson(const ActorShadow& shadow) {
        return std::string(R"({"active":)") + (shadow.active ? "true" : "false") +
            R"(,"strength":)" + Number(shadow.strength) + R"(,"direction":)" + Array(shadow.direction) +
            R"(,"offset":)" + Number(shadow.offset) + R"(,"mode":)" +
            (shadow.mode >= 0 ? std::to_string(shadow.mode) : "null") + "}";
    }
    static std::string LightJson(const Light& light) {
        return std::string(R"({"enabled":)") + (light.enabled ? "true" : "false") +
            R"(,"intensity":)" + Number(light.intensity) + R"(,"worldRotation":)" + Array(light.rotation) + "}";
    }
    std::string SpotJson(const SpotLights& lights) const {
        std::string out = "[";
        for (size_t i = 0; i < fixtureCount; ++i) {
            if (i) out += ',';
            const auto& spot = lights[i];
            if (!spot.found) { out += "null"; continue; }
            out += std::string(R"({"light":)") + LightJson(spot.light) +
                R"(,"position":)" + Array(spot.position) + R"(,"color":)" + Array(spot.color) +
                R"(,"range":)" + Number(spot.range) + R"(,"angle":)" + Number(spot.angle) +
                R"(,"mask":)" + std::to_string(spot.mask);
            if (fixtureCount > 3) {
                out += R"(,"renderingLayerMask":)";
                out += spotRenderingLayerMask ? std::to_string(spot.renderingLayerMask) : "null";
                out += R"(,"urpLightLayers":)";
                out += spot.urpLightLayers ? std::to_string(*spot.urpLightLayers) : "null";
                out += R"(,"urpShadowLayers":)";
                out += spot.urpShadowLayers ? std::to_string(*spot.urpShadowLayers) : "null";
            }
            out += "}";
        }
        return out + "]";
    }
    static std::string ActorJson(const ActorLight& actor, const char* source) {
        return std::string(R"({"available":)") + (actor.available ? "true" : "false") +
            R"(,"active":)" + (actor.active ? "true" : "false") +
            R"(,"source":")" + source + R"(","mainLightAngle":)" + Array(actor.angle) +
            R"(,"lightColor":)" + Array(actor.color) + R"(,"shadeColorMultiply":)" + Array(actor.shade) +
            R"(,"shadeColorAdditive":)" + Array(actor.fill) +
            R"(,"rimColor":)" + Array(actor.rim) + R"(,"rimAngle":)" + Array(actor.rimAngle) +
            R"(,"rimPower":)" + Number(actor.rimPower) + R"(,"additiveLightScale":)" + Number(actor.additional) +
            R"(,"giScale":)" + Number(actor.gi) + "}";
    }

    bool BeginSample(int frame, int shot, const Clock& clock, const Light& before) {
        if (samples.size() >= static_cast<size_t>(budget)) {
            if (otherLightLeases.empty()) Stop();
            status = "complete";
            return false;
        }
        currentFrame = frame;
        samples.push_back(Frame{frame, shot, 0, clock, before, before});
        return true;
    }

public:
    SpotLights ReadSpotlights(UnityIl2CppBridge& il) const {
        SpotLights samples{};
        if (!watchSpotlights) return samples;
        for (size_t i = 0; i < spotHandles.size(); ++i) {
            auto* light = spotHandles[i] ? il.gcTarget(spotHandles[i]) : nullptr;
            if (!light) continue;
            auto& spot = samples[i];
            spot.found = true;
            spot.light.enabled = il.ReadBool(spotEnabled, light);
            spot.light.intensity = il.ReadValue<float>(spotIntensity, light, NAN);
            spot.color = il.ReadValue<std::array<float, 4>>(spotColor, light, spot.color);
            spot.range = il.ReadValue<float>(spotRange, light, NAN);
            spot.angle = il.ReadValue<float>(spotAngle, light, NAN);
            spot.mask = il.ReadValue<int>(spotMask, light, -1);
            if (fixtureCount > 3) {
                spot.renderingLayerMask = il.ReadValue<uint32_t>(spotRenderingLayerMask, light);
                void* args[]{urpLightType};
                auto* additional = urpLightType && getCameraData ? il.Invoke(getCameraData, light, args) : nullptr;
                if (additional && urpLightLayerGetter)
                    spot.urpLightLayers = il.ReadValue<uint32_t>(urpLightLayerGetter, additional);
                if (additional && urpShadowLayerGetter)
                    spot.urpShadowLayers = il.ReadValue<uint32_t>(urpShadowLayerGetter, additional);
            }
            auto* transform = il.Invoke(cameraTransform, light);
            spot.position = il.ReadValue<std::array<float, 3>>(spotPosition, transform, spot.position);
            spot.light.rotation = il.ReadValue<Rotation>(spotRotation, transform, spot.light.rotation);
        }
        return samples;
    }

    bool ConnectStageDepth(UnityIl2CppBridge& il, const GakuHostApi& host, void* camera) {
        if (!Resolve(il) || !Install(il, host) || !depthType || !writeField) return false;
        bridge = &il;
        unityThread = GetCurrentThreadId();
        depthCamera = camera;
        depthStatus = "waiting_for_volume_blend";
        observer.store(this, std::memory_order_release);
        return true;
    }

    bool ObserveActorPhysicsVolume(void (*callback)(void*,const ShotPhysicsSample&),void* context) {
        if(!depthCamera || !bridge) return false;
        auto& il=*bridge;
        const auto assembly=GetModuleHandleW(L"GameAssembly.dll");
        const auto field=assembly ? reinterpret_cast<void*(*)(void*,const char*)>(
            GetProcAddress(assembly,"il2cpp_class_get_field_from_name")) : nullptr;
        auto* cls=il.FindClass("ActorAnimation","ActorAnimationParameter");
        if(!field || !cls) return false;
        physicsVolumeType=il.typeGetObject(il.classGetType(cls));
        physicsVolumeFields={field(cls,"weight"),field(cls,"swingPowerWeight")};
        if(!physicsVolumeType || !physicsVolumeFields[0] || !physicsVolumeFields[1]) return false;
        afterActorPhysicsVolume=callback;
        actorPhysicsContext=context;
        return true;
    }

    bool ObserveStageVolume(void (*callback)(void*, uint32_t, void*), void* context) {
        if (!depthCamera) return false;
        beforeStageVolume = callback;
        beforeStageVolumeContext = context;
        return true;
    }

    void SetStageDepth(bool enabled, float distance = NAN, float shift = 0.f, float spread = 1.f) {
        focusShift=shift;
        spreadFactor=spread;
        if (depthEnabled != enabled) depthStatus = "waiting_for_volume_blend";
        depthEnabled = enabled;
        depthDistance = distance;
    }

    const char* StageDepthStatus() const { return depthCamera ? depthStatus : "render_stack_hook_unavailable"; }
    bool HasStageDepth() const { return depthCamera != nullptr; }
    void SetBokehBudget(bool enabled) {
        limitBokeh = enabled;
        if (!enabled) bokehApplied = false;
    }
    bool BokehBudgetApplied() const { return bokehApplied; }
    uint64_t DepthHookCalls() const { return depthHookCalls; }
    uint64_t DepthHookNanoseconds() const { return depthHookNanoseconds; }

    void BindNativeProbeClock(UnityIl2CppBridge& il, void* camera) {
        auto* type = il.FindClass("UnityEngine.Playables", "PlayableDirector");
        if (!type) return;
        nativeDirectorTime = il.classGetMethod(type, "get_time", 0);
        auto* enabled = il.classGetMethod(type, "get_isActiveAndEnabled", 0);
        auto* cameraGo = il.Invoke(il.mComponentGetGo, camera);
        const auto cameraScene = cameraGo ? il.ReadSceneHandle(cameraGo) : 0;
        bool includeInactive = false;
        void* args[]{il.typeGetObject(il.classGetType(type)), &includeInactive};
        auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return;
        auto** directors = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        void* match = nullptr;
        void* fallback = nullptr;
        size_t count = 0;
        for (uintptr_t i = 0; i < il.arrayLength(list); ++i) {
            auto* director = directors[i];
            auto* go = director ? il.Invoke(il.mComponentGetGo, director) : nullptr;
            if (!go || (enabled && !il.ReadBool(enabled, director)) ||
                LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, go)) != L"MasterTimeline") continue;
            fallback = director;
            ++count;
            if (cameraScene && il.ReadSceneHandle(go) == cameraScene) {
                match = director;
                break;
            }
        }
        if (!match && count == 1) match = fallback;
        if (match) nativeDirectorHandle = il.gcNew(match, false);
        il.gcFree(pin);
    }

    void DisconnectStageDepth() {
        RestoreDepthLease();
        depthCamera = nullptr;
        beforeStageVolume = nullptr;
        beforeStageVolumeContext = nullptr;
        afterActorPhysicsVolume=nullptr;
        actorPhysicsContext=nullptr;
        depthDistance = NAN;
        spreadFactor=1.f;
        focusShift=0.f;
        depthEnabled = true;
        if (!Recording()) observer.store(nullptr, std::memory_order_release);
    }

    bool Start(UnityIl2CppBridge& il, const GakuHostApi& host, int frames, bool useNativeCamera,
               bool watchNamedSpots, int lightingScene, std::string_view fixtureMode, int fixture,
               const std::vector<int>& otherIds, bool rootSpotlight = false) {
        Stop();
        samples.clear();
        budget = blendHits = 0;
        nativeCapture = useNativeCamera;
        movementRootSpotlight = rootSpotlight;
        fixtureCount = fixtureMode.empty() ? 3 : spotNames.size();
        watchSpotlights = watchNamedSpots || fixtureCount > 3;
        receiverLayers = "[]";
        otherLightsInventory = "[]";
        sampledCameraPipeline = "null";
        visibleTargetId = 0;
        actorPassSample.Reset();
        actorResult = "null";
        setupLightsSample.Reset();
        rendererSetupSample.Reset();
        initializeRenderingDataSample.Reset();
        debugPassSample.Reset();
        debugUpdateSample.Reset();
        geometrySample.Reset();
        deferredSample.Reset();
        stencilSample.Reset();
        lightStencilIndex = stencilCount = spotListStart = spotListEnd = -1;
        geometryLayerMask.reset();
        geometryRenderingLayers.reset();
        cameraFastRendering.reset();
        const bool inspectVisible = fixtureMode == "visibleLights";
        suppressedOtherLights = 0;
        bloomObserved = bloomActive = false;
        const bool bloomOff = fixtureMode == "bloomOff";
        const bool isolateOne = fixtureMode == "omit" || fixtureMode == "only";
        const bool isolate = isolateOne || fixtureMode == "fiveLightsOff" || fixtureMode == "otherLightsOff" ||
                             fixtureMode == "customOff";
        if ((!fixtureMode.empty() && fixtureMode != "baseline" && fixtureMode != "inventory" && !inspectVisible && !bloomOff && !isolate) ||
            (fixtureMode == "customOff" && (otherIds.empty() || !lightingScene)) ||
            (inspectVisible && otherIds.size() != 1) ||
            (isolateOne && (fixture < 0 || static_cast<size_t>(fixture) >= spotNames.size()))) {
            status = "invalid_fixture_selection";
            return false;
        }
        if (!Resolve(il)) { status = "volume_metadata_unavailable"; return false; }
        if (bloomOff && (!bloomType || !writeField || useNativeCamera)) {
            status = "stage_bloom_isolation_unavailable";
            return false;
        }
        if (!Install(il, host)) { status = "volume_update_hook_unavailable"; return false; }
        if (inspectVisible) {
            if (!InstallVisibleLights(il)) { status = "visible_lights_hook_unavailable"; return false; }
            visibleTargetId = otherIds.front();
        }
        if (nativeCapture) {
            auto* camera = il.Invoke(il.mCameraMain, nullptr);
            nativeCameraHandle = camera ? il.gcNew(camera, false) : nullptr;
            if (!nativeCameraHandle) { status = "native_camera_unavailable"; return false; }
            BindNativeProbeClock(il, camera);
        }
        budget = std::clamp(frames, 1, 360);
        samples.reserve(budget);
        bridge = &il;
        if (watchSpotlights) ResolveSpotlights(il, lightingScene);
        if (fixtureCount > 3) receiverLayers = CaptureReceiverLayers(il);
        if (fixtureMode == "baseline") ScanOtherLights(FixtureScene(), false);
        if (fixtureMode == "inventory") {
            status = ScanOtherLights(lightingScene, false, {}, true) ? "complete" : "fixture_inventory_unavailable";
            return status == std::string_view("complete");
        }
        bool isolated = true;
        if (fixtureMode == "customOff") {
            isolated = ScanOtherLights(lightingScene, true, otherIds, true);
            if (isolated) fixtureDeadline = GetTickCount64() + 30000;
        } else if (isolate) {
            isolated = IsolateFixtures(fixtureMode, static_cast<size_t>(fixture), otherIds);
        }
        if (!isolated) {
            Stop();
            status = "fixture_isolation_unavailable";
            return false;
        }
        if (bloomOff) {
            suppressBloom = true;
            fixtureDeadline = GetTickCount64() + 8000;
        }
        unityThread = GetCurrentThreadId();
        status = "recording";
        observer.store(this, std::memory_order_release);
        return true;
    }

    void Stop() {
        RestoreFixtures();
        if (!depthCamera) observer.store(nullptr, std::memory_order_release);
        if (nativeCameraHandle && bridge) bridge->gcFree(nativeCameraHandle);
        nativeCameraHandle = nullptr;
        if (nativeDirectorHandle && bridge) bridge->gcFree(nativeDirectorHandle);
        nativeDirectorHandle = nativeDirectorTime = nullptr;
        for (auto& handle : spotHandles) {
            if (handle && bridge) bridge->gcFree(handle);
            handle = nullptr;
        }
        renderCamera = nullptr;
        currentFrame = -1;
        if (status == std::string_view("recording")) status = "stopped";
    }

    void Shutdown() {
        DisconnectStageDepth();
        Stop();
        for (auto* hook : {actorPassTarget, stencilSpotTarget, executeDeferredTarget, renderGeometryTarget, debugPassTarget,
                           updateVisibleTarget, initializeRenderingDataTarget, rendererSetupTarget, setupLightsTarget, target})
            if (hook) hooks.release(hooks.context, hook);
        actorPassTarget = stencilSpotTarget = executeDeferredTarget = renderGeometryTarget = debugPassTarget =
            updateVisibleTarget = initializeRenderingDataTarget = rendererSetupTarget = setupLightsTarget = target = nullptr;
    }

    bool Recording() const { return status == std::string_view("recording"); }
    bool RecordingStage() const { return Recording() && !nativeCapture; }
    void ExpireFixtureIsolation() {
        if (fixtureDeadline && GetTickCount64() >= fixtureDeadline) {
            Stop();
            status = "fixture_isolation_timeout";
        }
    }

    bool BeginFrame(void* camera, int shot, const Clock& clock, const Light& before) {
        if (!RecordingStage() || clock.stage < 0.) return false;
        const auto frame = bridge->ReadValue<int>(frameCount, nullptr, -1);
        if (frame < 0 || frame == currentFrame || !BeginSample(frame, shot, clock, before)) return false;
        renderCamera = camera;
        auto& entry = samples.back();
        auto* data = CameraData(camera);
        auto* stack = data ? bridge->Invoke(cameraStack, data) : nullptr;
        if (stack) entry.beforeSource = "camera_stack";
        else {
            stack = bridge->Invoke(globalStack, bridge->Invoke(globalInstance, nullptr));
            if (stack) entry.beforeSource = "global_stack";
        }
        entry.beforeBlend = SampleStack(stack);
        if (watchSpotlights) entry.spotsAtCameraBegin = ReadSpotlights(*bridge);
        return true;
    }

    void RecordCameraTiming(double renderTime, double cameraTime, const std::array<float, 3>& position,
                            const ActorPose& actor) {
        auto& current = samples.back();
        current.renderTime = renderTime;
        current.cameraTime = cameraTime;
        current.cameraPosition = position;
        current.actorAtRender = actor;
    }

    void Corrected(const Light& after) {
        if (Recording() && !samples.empty() && samples.back().frame == currentFrame)
            samples.back().afterCorrection = after;
    }

    std::string Report(size_t offset, size_t limit) const {
        std::string out = std::string(R"({"status":")") + status +
            R"(","camera":")" + (nativeCapture ? "native_main" : "stage_preset") +
            R"(","sampleCount":)" + std::to_string(samples.size()) +
            R"(,"sampleTarget":)" + std::to_string(budget) + R"(,"framesWithVolumeBlend":)" + std::to_string(blendHits);
        if (watchSpotlights) {
            out += R"(,"spotlightOrder":["Spot Light_C","Spot Light_L","Spot Light_R")";
            if (fixtureCount > 3)
                out += movementRootSpotlight ? R"(,"Spot Light_S_01","Point Light_Actor"])" :
                    R"(,"Spot Light_S","Point Light_Actor"])";
            else out += "]";
        }
        if (fixtureCount > 3)
            out += R"(,"receiverLayers":)" + receiverLayers +
                   R"(,"otherLights":)" + otherLightsInventory +
                   R"(,"cameraPipeline":)" + sampledCameraPipeline +
                   R"(,"suppressedOtherLights":)" + std::to_string(suppressedOtherLights);
        if (visibleTargetId) {
            out += R"(,"visibleLights":{"targetId":)" + std::to_string(visibleTargetId) +
                R"(,"setupLights":)" + setupLightsSample.Json() +
                R"(,"actorPassHooked":)" + (actorPassTarget ? "true" : "false") +
                R"(,"actorPass":)" + actorPassSample.Json() +
                R"(,"actorLighting":)" + actorResult +
                R"(,"rendererSetupHooked":)" + (rendererSetupTarget ? "true" : "false") +
                R"(,"rendererSetup":)" + rendererSetupSample.Json() +
                R"(,"initializeRenderingDataHooked":)" + (initializeRenderingDataTarget ? "true" : "false") +
                R"(,"initializeRenderingData":)" + initializeRenderingDataSample.Json() +
                R"(,"debugPassHooked":)" + (debugPassTarget ? "true" : "false") +
                R"(,"debugPass":)" + debugPassSample.Json() +
                R"(,"updateVisibleLights":)" + debugUpdateSample.Json() + "}";
            out += R"(,"drawPasses":{"cameraFastRendering":)" +
                std::string(cameraFastRendering ? (*cameraFastRendering ? "true" : "false") : "null") +
                R"(,"geometryHooked":)" + (renderGeometryTarget ? "true" : "false") +
                R"(,"geometry":)" + geometrySample.Json() +
                R"(,"geometryLayerMask":)" + (geometryLayerMask ? std::to_string(*geometryLayerMask) : "null") +
                R"(,"geometryRenderingLayers":)" + (geometryRenderingLayers ? std::to_string(*geometryRenderingLayers) : "null") +
                R"(,"deferredHooked":)" + (executeDeferredTarget ? "true" : "false") +
                R"(,"deferred":)" + deferredSample.Json() +
                R"(,"stencilSpotHooked":)" + (stencilSpotTarget ? "true" : "false") +
                R"(,"stencilSpot":)" + stencilSample.Json() +
                R"(,"stencilCount":)" + std::to_string(stencilCount) +
                R"(,"targetStencilIndex":)" + std::to_string(lightStencilIndex) +
                R"(,"spotListStart":)" + std::to_string(spotListStart) +
                R"(,"spotListEnd":)" + std::to_string(spotListEnd) + "}";
        }
        size_t disabledLeasedLights = 0;
        if (bridge) {
            for (auto* handle : otherLightLeases) {
                auto* light = bridge->gcTarget(handle);
                if (light && !bridge->ReadBool(spotGetEnabled, light)) ++disabledLeasedLights;
            }
        }
        out += R"(,"disabledLeasedLights":)" + std::to_string(disabledLeasedLights);
        out += R"(,"vlBloomObserved":)" + std::string(bloomObserved ? "true" : "false") +
            R"(,"vlBloomActiveBeforeIsolation":)" + (bloomActive ? "true" : "false") +
            R"(,"vlBloomIsolated":)" + (!bloomLeases.empty() ? "true" : "false");
        out += R"(,"frames":[)";
        const auto end = std::min(samples.size(), offset + limit);
        for (size_t i=offset; i<end; ++i) {
            if (i != offset) out += ',';
            const auto& row = samples[i];
            const auto actorJson = [](const ActorPose& actor) {
                return actor.id == 0 ? std::string("null") :
                    R"({"id":)" + std::to_string(actor.id) + R"(,"root":)" + Array(actor.root) +
                    R"(,"hips":)" + Array(actor.hips) + R"(,"head":)" + Array(actor.head) + "}";
            };
            out += R"({"frame":)" + std::to_string(row.frame) + R"(,"shot":)" + std::to_string(row.shot) +
                R"(,"playing":)" + (row.clock.playing ? "true" : "false") +
                R"(,"renderTime":)" + Number(row.renderTime) + R"(,"cameraTime":)" + Number(row.cameraTime) +
                R"(,"cameraPosition":[)" + Number(row.cameraPosition[0]) + "," + Number(row.cameraPosition[1]) +
                "," + Number(row.cameraPosition[2]) + "]" +
                R"(,"actorAfterTimeline":)" + actorJson(row.clock.actorAfterTimeline) +
                R"(,"actorAtRender":)" + actorJson(row.actorAtRender) +
                R"(,"stageTime":)" + Number(row.clock.stage) + R"(,"lightTime":)" + Number(row.clock.light) +
                R"(,"equipmentTime":)" + Number(row.clock.equipment) + R"(,"expectedIntensity":)" + Number(row.clock.expectedIntensity) +
                R"(,"lightAfterTimeline":)" + LightJson(row.clock.afterTimeline) +
                R"(,"lightBeforeRender":)" + LightJson(row.beforeRender) +
                R"(,"lightAfterCorrection":)" + LightJson(row.afterCorrection) +
                R"(,"actorLightingAtCameraBegin":)" + ActorJson(row.beforeBlend, row.beforeSource) +
                R"(,"actorLightingAfterVolumeBlend":)" + ActorJson(row.afterBlend, row.afterSource) +
                R"(,"actorShadowAfterVolumeBlend":)" + ShadowJson(row.shadowAfterBlend) +
                R"(,"volumeLayerMask":)" + (row.updates ? std::to_string(static_cast<uint32_t>(row.volumeMask)) : "null") +
                R"(,"matchingVolumeUpdates":)" + std::to_string(row.updates);
            const auto optionalBool = [](std::optional<bool> value) {
                return value ? (*value ? "true" : "false") : "null";
            };
            if (row.updates) {
                out += std::string(R"(,"postProcessingAfterVolumeBlend":{"cameraEnabled":)") +
                    optionalBool(row.cameraPostProcessing) + R"(,"fastRendering":)" +
                    optionalBool(row.fastRendering) + R"(,"bloomActive":)" +
                    optionalBool(row.bloomAfterBlend) + R"(,"bloomIntensity":)" +
                    Number(row.bloomIntensity) + R"(,"bloomThreshold":)" + Number(row.bloomThreshold) +
                    R"(,"colorAdjustmentsActive":)" + optionalBool(row.colorAdjustmentsAfterBlend) +
                    R"(,"postExposure":)" + Number(row.postExposure) +
                    R"(,"contrast":)" + Number(row.postContrast) +
                    R"(,"saturation":)" + Number(row.postSaturation) +
                    R"(,"hueShift":)" + Number(row.postHueShift) +
                    R"(,"colorFilter":)" + Array(row.postColorFilter) + "}";
            }
            const auto& depth = row.depthAfterBlend;
            if (depth.available) {
                out += std::string(R"(,"depthOfFieldAfterBlend":{"active":)") + (depth.active ? "true" : "false") +
                    R"(,"overridesFocalPoint":)" + (depth.parameters[0].overridden ? "true" : "false");
                for (size_t p = 0; p < depthParameters.size(); ++p) {
                    const auto& parameter = depth.parameters[p];
                    out += std::string(",\"") + depthParameters[p].name + "\":";
                    if (!parameter.present) out += "null";
                    else if (depthParameters[p].type == DepthValueType::Boolean) out += parameter.value ? "true" : "false";
                    else out += Number(parameter.value);
                }
                out += R"(,"overrides":{)";
                for (size_t p = 0; p < depthParameters.size(); ++p) {
                    if (p) out += ",";
                    const auto& parameter = depth.parameters[p];
                    out += std::string("\"") + depthParameters[p].name + "\":" +
                        (!parameter.present ? "null" : parameter.overridden ? "true" : "false");
                }
                out += "}}";
            }
            if (watchSpotlights) {
                out += R"(,"spotlightsAfterTimeline":)" + SpotJson(row.clock.spotsAfterTimeline) +
                    R"(,"spotlightsAtCameraBegin":)" + SpotJson(row.spotsAtCameraBegin) +
                    R"(,"spotlightsAfterVolumeBlend":)" + SpotJson(row.spotsAfterBlend);
            }
            out += "}";
        }
        return out + "]}";
    }
};
}

