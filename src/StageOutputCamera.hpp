#pragma once

#include <optional>

#include "UnityStageRuntime.hpp"
#include "StageTaaSettings.hpp"

namespace GakuStage {

class StageOutputCamera {
    void *root{}, *output{}, *source{}, *brain{}, *sourceBrain{};
    void *setEnabled{}, *getEnabled{}, *setActive{}, *destroy{}, *alive{};
    void *canvasGetCamera{}, *canvasSetCamera{};
    void *getTarget{}, *setTarget{}, *getVlTarget{}, *setVlTarget{}, *sourceVlData{}, *outputVlData{};
    void *outputUrpData{}, *getVolumeMask{}, *setVolumeMask{};
    uint32_t originalVolumeMask{};
    std::vector<void*> photoCanvases;
    bool sourceSuspended{}, sourceBrainSuspended{};
    std::optional<bool> testOriginalOcclusion;
    const char* failure{};
    StageTaaSettings taa;

    bool Exists(UnityIl2CppBridge& il, void* value) const {
        void* args[]{value};
        return value && il.ReadValue<bool>(alive, nullptr, false, args);
    }

    static bool CopyUrp(UnityIl2CppBridge& il, void* klass, void* from, void* to) {
        auto* module = GetModuleHandleW(L"GameAssembly.dll");
        const auto field = reinterpret_cast<void*(*)(void*, const char*)>(GetProcAddress(module, "il2cpp_class_get_field_from_name"));
        const auto read = reinterpret_cast<void(*)(void*, void*, void*)>(GetProcAddress(module, "il2cpp_field_get_value"));
        const auto write = reinterpret_cast<void(*)(void*, void*, void*)>(GetProcAddress(module, "il2cpp_field_set_value"));
        if (!field || !read || !write) return false;
        // Copy serialized render settings. Per-camera caches, volume stacks and histories stay private.
        for (const char* name : {"m_RendererIndex", "m_CameraType", "m_RenderShadows", "m_RequiresDepthTextureOption",
            "m_RequiresOpaqueTextureOption", "m_VolumeLayerMask", "m_RenderPostProcessing", "m_Antialiasing",
            "m_AntialiasingQuality", "m_StopNaN", "m_Dithering", "m_ClearDepth", "m_AllowXRRendering",
            "m_AllowHDROutput", "m_RenderScale", "m_FastRendering", "m_NeedsAlphaChannel"}) {
            auto* member = field(klass, name);
            if (!member) {
                if (std::strcmp(name, "m_RendererIndex") == 0 || std::strcmp(name, "m_VolumeLayerMask") == 0) return false;
                continue;
            }
            alignas(double) std::array<unsigned char, 8> value{};
            read(from, member, value.data());
            write(to, member, value.data());
        }
        auto* stack = il.classGetMethod(klass, "get_cameraStack", 0);
        auto* original = il.Invoke(stack, from);
        if (!original) return true;
        auto* target = il.Invoke(stack, to);
        const auto objectClass = reinterpret_cast<void*(*)(void*)>(GetProcAddress(module, "il2cpp_object_get_class"));
        if (!target || !objectClass) return false;
        auto* list = objectClass(original);
        auto* getCount = il.classGetMethod(list, "get_Count", 0);
        auto* getItem = il.classGetMethod(list, "get_Item", 1);
        auto* add = il.classGetMethod(list, "Add", 1);
        const auto count = il.ReadValue<int>(getCount, original, -1);
        if (count < 0 || count > 32 || (count && (!getItem || !add))) return false;
        for (int i = 0; i < count; ++i) {
            void* index[]{&i};
            if (auto* overlay = il.Invoke(getItem, original, index)) {
                void* args[]{overlay};
                if (!il.InvokeSetter(add, target, args)) return false;
            }
        }
        return true;
    }

    bool TransferPhotoCanvases(UnityIl2CppBridge& il, void* original, void* camera) {
        auto* canvas = il.FindClass("UnityEngine", "Canvas");
        if (!canvas) return false;
        canvasGetCamera = il.classGetMethod(canvas, "get_worldCamera", 0);
        canvasSetCamera = il.classGetMethod(canvas, "set_worldCamera", 1);
        auto* getMode = il.classGetMethod(canvas, "get_renderMode", 0);
        if (!canvasGetCamera || !canvasSetCamera || !getMode) return false;
        bool inactive = false;
        void* args[]{il.typeGetObject(il.classGetType(canvas)), &inactive};
        auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (!pin) return false;
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
        bool success = true;
        for (uintptr_t i = 0, count = il.arrayLength(list); i < count; ++i) {
            auto* object = objects[i];
            if (!object || il.ReadValue<int>(getMode, object, -1) != 1 ||
                il.Invoke(canvasGetCamera, object) != original) continue;
            auto* handle = il.gcNew(object, false);
            if (!handle) { success = false; break; }
            photoCanvases.push_back(handle);
            void* replacement[]{camera};
            if (!il.InvokeSetter(canvasSetCamera, object, replacement) || il.Invoke(canvasGetCamera, object) != camera) { success = false; break; }
        }
        il.gcFree(pin);
        return success;
    }

public:
    void* Output(UnityIl2CppBridge& il) const { return output ? il.gcTarget(output) : nullptr; }
    void* Source(UnityIl2CppBridge& il) const { return source ? il.gcTarget(source) : nullptr; }
    void* Brain(UnityIl2CppBridge& il) const { return brain ? il.gcTarget(brain) : nullptr; }
    bool Visible() const { return sourceSuspended; }
    const std::string& TaaStatus() const { return taa.Status(); }
    void* NativePresentationTexture(UnityIl2CppBridge& il) const {
        return outputVlData && getVlTarget ? il.Invoke(getVlTarget, il.gcTarget(outputVlData)) : nullptr;
    }
    void* PresentationTexture(UnityIl2CppBridge& il) const {
        // Capture runs before SyncTargets. Never expose the scratch render.
        if (settlingTarget) {
            if (auto* original=Source(il); original && getTarget)
                if (auto* target=il.Invoke(getTarget,original)) return target;
            return sourceVlData && getVlTarget ? il.Invoke(getVlTarget,il.gcTarget(sourceVlData)) : nullptr;
        }
        auto* camera = Output(il);
        if (camera && getTarget) {
            if (auto* target = il.Invoke(getTarget, camera)) return target;
        }
        return NativePresentationTexture(il);
    }
    bool RendersDirectly(UnityIl2CppBridge& il) const {
        auto* camera = Output(il);
        if (!camera || !getTarget || il.Invoke(getTarget, camera)) return false;
        return !outputVlData || !il.Invoke(getVlTarget, il.gcTarget(outputVlData));
    }
    const char* Failure() const { return failure; }
    bool OriginalSuspended(UnityIl2CppBridge& il) const {
        auto* camera = Source(il);
        return sourceSuspended && Exists(il, camera) && !il.ReadBool(getEnabled, camera);
    }

    uint32_t IncludeVolumeLayers(UnityIl2CppBridge& il, uint32_t layers) {
        auto* data = outputUrpData ? il.gcTarget(outputUrpData) : nullptr;
        if (!data || !getVolumeMask) return 0;
        const uint32_t current = il.ReadValue<uint32_t>(getVolumeMask, data);
        uint32_t desired = originalVolumeMask | layers;
        if (desired == current) return current;
        void* args[]{&desired};
        if (setVolumeMask) il.InvokeSetter(setVolumeMask, data, args);
        return il.ReadValue<uint32_t>(getVolumeMask, data);
    }

    // Keep the photography UI on its last complete texture for the render
    // that moves shadow casters between sets. SyncTargets restores it next tick.
    void* settlingTarget{};
    void* releaseTemporary{};
    void ReleaseTransient(UnityIl2CppBridge& il) {
        if (!settlingTarget) return;
        void* args[]{il.gcTarget(settlingTarget)};
        // ReleaseTemporary is static. InvokeSetter rejects null instances.
        if (args[0]) il.Invoke(releaseTemporary,nullptr,args);
        il.gcFree(settlingTarget);
        settlingTarget=nullptr;
    }
    bool SettleCut(UnityIl2CppBridge& il) {
        auto* camera=Output(il);
        if (!camera || settlingTarget || !il.objectUnbox) return false;
        auto* target=il.Invoke(getTarget,camera);
        auto* vl=NativePresentationTexture(il);
        if ((!target && !vl) || (target && vl && target!=vl)) return false;
        auto* rt=il.FindClass("UnityEngine","RenderTexture");
        if (!rt) return false;
        auto* acquire=il.FindMethodWithParams(rt,"GetTemporary",1,"RenderTextureDescriptor");
        releaseTemporary=il.classGetMethod(rt,"ReleaseTemporary",1);
        auto* descriptor=il.classGetMethod(rt,"get_descriptor",0);
        if (!acquire || !releaseTemporary || !descriptor) return false;
        auto* desc=il.Invoke(descriptor,target?target:vl);
        if (!desc) return false;
        void* args[]{il.objectUnbox(desc)};
        auto* temp=args[0]?il.Invoke(acquire,nullptr,args):nullptr;
        if (!temp) return false;
        args[0]=temp;
        settlingTarget=il.gcNew(temp,false);
        if (!settlingTarget) { il.Invoke(releaseTemporary,nullptr,args); return false; }
        if ((target && !il.InvokeSetter(setTarget,camera,args)) ||
            (vl && !il.InvokeSetter(setVlTarget,il.gcTarget(outputVlData),args))) {
            SyncTargets(il);
            return false;
        }
        return true;
    }
    bool SyncTargets(UnityIl2CppBridge& il) {
        auto* original = Source(il);
        auto* camera = Output(il);
        if (!Exists(il, original) || !Exists(il, camera)) return false;
        // The photography UI reads the game's existing render texture.
        // Use its current target even if the game recreates the texture after resizing.
        auto* target = il.Invoke(getTarget, original);
        void* args[]{target};
        if (il.Invoke(getTarget, camera) != target &&
            (!il.InvokeSetter(setTarget, camera, args) || il.Invoke(getTarget, camera) != target)) return false;
        if (!sourceVlData) { ReleaseTransient(il); return true; }
        auto* from = il.gcTarget(sourceVlData);
        auto* to = il.gcTarget(outputVlData);
        if (!Exists(il, from) || !Exists(il, to)) return false;
        void* vlArgs[]{il.Invoke(getVlTarget, from)};
        if (il.Invoke(getVlTarget,to)!=vlArgs[0] &&
            (!il.InvokeSetter(setVlTarget,to,vlArgs) || il.Invoke(getVlTarget,to)!=vlArgs[0])) return false;
        ReleaseTransient(il);
        return true;
    }

    bool Create(UnityIl2CppBridge& il, void* original) {
        failure = "舞台相机创建失败：缺少摄影相机或 Unity 相机类型。";
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* camera = il.FindClass("UnityEngine", "Camera");
        auto* obj = il.FindClass("UnityEngine", "Object");
        auto* data = il.FindClass("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData");
        auto* brainClass = il.FindClass("Cinemachine", "CinemachineBrain");
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        if (!original || !go || !camera || !obj || !data || !brainClass || !assembly) return false;
        const auto allocate = reinterpret_cast<void*(*)(void*)>(GetProcAddress(assembly, "il2cpp_object_new"));
        auto* ctor = il.FindMethodWithParams(go, ".ctor", 1, "String");
        auto* add = il.FindMethodWithParams(go, "AddComponent", 1, "System.Type");
        auto* get = il.FindMethodWithParams(go, "GetComponent", 1, "System.Type");
        auto* tag = il.FindMethodWithParams(go, "set_tag", 1, "String");
        auto* copy = il.FindMethodWithParams(camera, "CopyFrom", 1, "Camera");
        auto* resetProjection = il.classGetMethod(camera, "ResetProjectionMatrix", 0);
        auto* resetView = il.classGetMethod(camera, "ResetWorldToCameraMatrix", 0);
        getTarget = il.classGetMethod(camera, "get_targetTexture", 0);
        setTarget = il.classGetMethod(camera, "set_targetTexture", 1);
        setEnabled = il.classGetMethod(camera, "set_enabled", 1);
        getEnabled = il.classGetMethod(camera, "get_enabled", 0);
        setActive = il.classGetMethod(go, "SetActive", 1);
        destroy = il.FindMethodWithParams(obj, "Destroy", 1, "UnityEngine.Object");
        alive = il.classGetMethod(obj, "op_Implicit", 1);
        failure = "舞台相机创建失败：缺少所需的 Unity 相机接口。";
        if (!allocate || !ctor || !add || !get || !tag || !copy || !resetProjection || !resetView ||
            !getTarget || !setTarget || !setEnabled || !getEnabled || !setActive || !destroy || !alive) return false;
        failure = "舞台相机创建失败：摄影相机未启用。";
        if (!il.ReadBool(getEnabled, original)) return false;
        failure = "舞台相机创建失败：无法读取摄影相机的 URP 配置。";
        auto* owner = il.Invoke(il.mComponentGetGo, original);
        void* dataArgs[]{il.typeGetObject(il.classGetType(data))};
        auto* originalData = owner && dataArgs[0] ? il.Invoke(get, owner, dataArgs) : nullptr;
        if (!originalData) return false;
        failure = "舞台相机创建失败：无法创建相机对象。";
        auto* gameObject = allocate(go);
        void* nameArgs[]{il.stringNew("GakuStage Live Output")};
        if (!gameObject || !nameArgs[0] || !il.InvokeSetter(ctor, gameObject, nameArgs)) return false;
        root = il.gcNew(gameObject, false);
        if (!root) {
            void* args[]{gameObject};
            il.Invoke(destroy, nullptr, args);
            return false;
        }
        source = il.gcNew(original, false);
        bool hidden = false;
        void* inactive[]{&hidden};
        if (!source || !il.InvokeSetter(setActive, gameObject, inactive)) return false;
        void* cameraArgs[]{il.typeGetObject(il.classGetType(camera))};
        auto* cameraObject = cameraArgs[0] ? il.Invoke(add, gameObject, cameraArgs) : nullptr;
        if (!cameraObject || !(output = il.gcNew(cameraObject, false))) return false;
        failure = "舞台相机创建失败：无法复制摄影相机的基础设置。";
        void* copyArgs[]{original};
        void* tagArgs[]{il.stringNew("MainCamera")};
        if (!tagArgs[0] || !il.InvokeSetter(copy, cameraObject, copyArgs) ||
            !il.InvokeSetter(resetProjection, cameraObject, nullptr) || !il.InvokeSetter(resetView, cameraObject, nullptr) ||
            !il.InvokeSetter(tag, gameObject, tagArgs)) return false;
        failure = "舞台相机创建失败：无法复制 URP 渲染和叠加相机设置。";
        auto* cameraData = il.Invoke(add, gameObject, dataArgs);
        if (!cameraData || !CopyUrp(il, data, originalData, cameraData)) return false;
        // Optional on older URP builds. Run once, before the first rendered frame.
        taa.Copy(StageTaaSettings::Api::Resolve(), data, originalData, cameraData);
        outputUrpData = il.gcNew(cameraData, false);
        getVolumeMask = il.classGetMethod(data, "get_volumeLayerMask", 0);
        setVolumeMask = il.classGetMethod(data, "set_volumeLayerMask", 1);
        originalVolumeMask = il.ReadValue<uint32_t>(getVolumeMask, cameraData);
        failure = "舞台相机创建失败：无法设置场景可见层。";
        if (il.mCameraGetOverride && il.mCameraSetOverride) {
            auto mask = il.ReadValue<uint64_t>(il.mCameraGetOverride, original);
            void* maskArgs[]{&mask};
            if (!il.InvokeSetter(il.mCameraSetOverride, cameraObject, maskArgs)) return false;
        }
        failure = "舞台相机创建失败：无法接入摄影的渲染纹理。";
        if (auto* vlData = il.FindClass("VL.Rendering", "VLSRPAdditionalCameraData")) {
            void* vlType[]{il.typeGetObject(il.classGetType(vlData))};
            auto* originalVl = vlType[0] ? il.Invoke(get, owner, vlType) : nullptr;
            if (originalVl) {
                auto* outputVl = il.Invoke(add, gameObject, vlType);
                getVlTarget = il.classGetMethod(vlData, "get_targetTexture", 0);
                setVlTarget = il.classGetMethod(vlData, "set_targetTexture", 1);
                if (!outputVl || !getVlTarget || !setVlTarget) return false;
                sourceVlData = il.gcNew(originalVl, false);
                outputVlData = il.gcNew(outputVl, false);
                if (!sourceVlData || !outputVlData) return false;
            }
        }
        if (!SyncTargets(il)) return false;
        failure = "舞台相机创建失败：无法初始化 Cinemachine 驱动。";
        void* brainArgs[]{il.typeGetObject(il.classGetType(brainClass))};
        auto* originalBrain = owner && brainArgs[0] ? il.Invoke(get, owner, brainArgs) : nullptr;
        if (originalBrain && !(sourceBrain = il.gcNew(originalBrain, false))) return false;
        auto* brainObject = brainArgs[0] ? il.Invoke(add, gameObject, brainArgs) : nullptr;
        if (!brainObject || !(brain = il.gcNew(brainObject, false))) return false;
        auto* brainEnabled = il.classGetMethod(brainClass, "set_enabled", 1);
        if (!brainEnabled || !il.InvokeSetter(brainEnabled, brainObject, inactive)) return false;
        failure = nullptr;
        return true;
    }

    bool ApplyNativeOcclusionTest(UnityIl2CppBridge& il, bool requested) {
        if (!requested && !testOriginalOcclusion.has_value()) return false;
        auto* camera = Output(il);
        if (!Visible() || !Exists(il, camera) || !il.mCameraGetOcclusion || !il.mCameraSetOcclusion)
            return false;
        const bool current = il.ReadBool(il.mCameraGetOcclusion, camera);
        if (requested && !testOriginalOcclusion) testOriginalOcclusion = current;
        if (!testOriginalOcclusion) return false;
        bool desired = requested || *testOriginalOcclusion;
        void* args[]{&desired};
        if (current != desired && (!il.InvokeSetter(il.mCameraSetOcclusion, camera, args) ||
            il.ReadBool(il.mCameraGetOcclusion, camera) != desired)) return false;
        if (!requested) testOriginalOcclusion.reset();
        return requested;
    }

    bool Show(UnityIl2CppBridge& il) {
        if (sourceSuspended) return OriginalSuspended(il);
        auto* original = Source(il);
        auto* camera = Output(il);
        if (!Exists(il, original) || !Exists(il, camera)) return false;
        bool on = true, off = false;
        void* enable[]{&on}, *disable[]{&off};
        if (auto* originalBrain = sourceBrain ? il.gcTarget(sourceBrain) : nullptr;
            originalBrain && il.ReadBool(getEnabled, originalBrain)) {
            sourceBrainSuspended = il.InvokeSetter(setEnabled, originalBrain, disable);
            if (!sourceBrainSuspended) return false;
        }
        if (!il.InvokeSetter(setEnabled, camera, enable) || !il.InvokeSetter(setActive, il.gcTarget(root), enable))
            return false;
        // Keep a live event camera throughout the swap. The caller rolls
        // back partially transferred canvases via Clear on any failure.
        if (!il.ReadBool(getEnabled, camera) || !TransferPhotoCanvases(il, original, camera)) return false;
        sourceSuspended = il.InvokeSetter(setEnabled, original, disable);
        return OriginalSuspended(il);
    }

    void Clear(UnityIl2CppBridge& il) {
        if (settlingTarget) SyncTargets(il);
        testOriginalOcclusion.reset();
        auto* gameObject = root ? il.gcTarget(root) : nullptr;
        auto* original = Source(il);
        auto* camera = Output(il);
        if (sourceSuspended && Exists(il, original)) {
            bool on = true;
            void* enabled[]{&on};
            il.InvokeSetter(setEnabled, original, enabled);
        }
        for (auto* handle : photoCanvases) {
            auto* canvas = il.gcTarget(handle);
            if (camera && Exists(il, canvas) && il.Invoke(canvasGetCamera, canvas) == camera) {
                void* args[]{Exists(il, original) ? original : nullptr};
                il.InvokeSetter(canvasSetCamera, canvas, args);
            }
            il.gcFree(handle);
        }
        photoCanvases.clear();
        if (Exists(il, gameObject)) {
            bool off = false;
            void* inactive[]{&off};
            il.InvokeSetter(setActive, gameObject, inactive);
        }
        // If either camera vanished before SyncTargets, retire the loan
        // after deactivating the remaining output.
        ReleaseTransient(il);
        if (auto* originalBrain = sourceBrain ? il.gcTarget(sourceBrain) : nullptr;
            sourceBrainSuspended && Exists(il, originalBrain)) {
            bool on = true;
            void* enabled[]{&on};
            il.InvokeSetter(setEnabled, originalBrain, enabled);
        }
        if (Exists(il, gameObject)) {
            void* args[]{gameObject};
            il.Invoke(destroy, nullptr, args);
        }
        for (auto* handle : {brain, output, root, source, sourceBrain, sourceVlData, outputVlData, outputUrpData})
            if (handle) il.gcFree(handle);
        root = output = source = brain = sourceBrain = nullptr;
        sourceVlData = outputVlData = outputUrpData = nullptr;
        taa = {};
        sourceSuspended = sourceBrainSuspended = false;
    }
};

}
