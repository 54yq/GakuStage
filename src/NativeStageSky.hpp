#pragma once

#include <cmath>
#include "PhotographyLighting.hpp"

namespace GakuStage {

class NativeStageSky {
    using Color = std::array<float, 4>;
    static constexpr Color black{0.f, 0.f, 0.f, 1.f};
    static constexpr int skybox = 1;
    static constexpr int solidColor = 2;
    struct CameraClear {
        void* handle{};
        int flags{};
        Color color{};
        int appliedFlags{};
    };
    std::array<CameraClear, 2> cameras{};
    void *getClearFlags{}, *setClearFlags{}, *getBackgroundColor{}, *setBackgroundColor{};

    void RestoreCamera(UnityIl2CppBridge& il, CameraClear& entry) {
        if (!entry.handle) return;
        if (auto* camera = il.gcTarget(entry.handle)) {
            if (il.ReadValue<int>(getClearFlags, camera, -1) == entry.appliedFlags) {
                void* args[]{&entry.flags};
                il.InvokeSetter(setClearFlags, camera, args);
            }
            if (entry.appliedFlags == solidColor && il.ReadValue<Color>(getBackgroundColor, camera) == black) {
                void* args[]{entry.color.data()};
                il.InvokeSetter(setBackgroundColor, camera, args);
            }
        }
        il.gcFree(entry.handle);
        entry = {};
    }

    bool ApplyCamera(UnityIl2CppBridge& il, CameraClear& entry, void* camera, int targetFlags) {
        if (entry.handle && (il.gcTarget(entry.handle) != camera || entry.appliedFlags != targetFlags)) RestoreCamera(il, entry);
        if (!camera || !getClearFlags || !setClearFlags || !getBackgroundColor || !setBackgroundColor)
            return false;
        auto flags = il.ReadValue<int>(getClearFlags, camera, -1);
        auto color = il.ReadValue<Color>(getBackgroundColor, camera, {NAN, NAN, NAN, NAN});
        if (flags < 0 || !std::all_of(color.begin(), color.end(), [](float v) { return std::isfinite(v); }))
            return false;
        if (!entry.handle) {
            entry = {il.gcNew(camera, false), flags, color, targetFlags};
            if (!entry.handle) return false;
        }
        if (flags != targetFlags) entry.flags = flags;
        if (color != black) entry.color = color;
        auto targetColor = black;
        void* colorArgs[]{targetColor.data()};
        void* flagsArgs[]{&targetFlags};
        const bool colorApplied = targetFlags == skybox || color == black || il.InvokeSetter(setBackgroundColor, camera, colorArgs);
        const bool flagsApplied = flags == targetFlags || il.InvokeSetter(setClearFlags, camera, flagsArgs);
        return colorApplied && flagsApplied && il.ReadValue<int>(getClearFlags, camera, -1) == targetFlags;
    }

    struct Exposure { void* material{}; float original{}; };
    std::array<Exposure, 2> exposures{};
    void *getSceneSky{}, *getCameraSky{}, *getComponent{}, *skyType{}, *property{};
    void* cachedPointerField{};
    void* getInstanceId{};
    void* previousSceneMaterial{};
    bool sceneMaterialWritten{};
    void (*setSceneSkyNative)(void*){};
    void* (*getSceneSkyNative)(){};
    void (*getActiveSceneNative)(int32_t*){};
    bool (*setActiveSceneNative)(const int32_t*){};
    void* stageMaterial{};
    int32_t inspectedScene{};
    bool nativeSkyActive{};
    const char* skyStatus = "idle";
    const char* skySource = "none";
    void* materialClass{};
    void *hasProperty{}, *getFloat{}, *setFloat{};
    void *volumeClass{}, *sharedProfile{}, *getProfile{}, *hasInstanceProfile{}, *profileComponents{}, *cloudClass{}, *cloudActive{};
    void (*readField)(void*, void*, void*){};
    void (*writeField)(void*, void*, void*){};
    void* (*objectClass)(void*){};
    std::vector<void*> clouds;
    ULONGLONG nextCloudScan{};
    bool attempted{}, active{};

    float ReadExposure(UnityIl2CppBridge& il, void* material) const {
        void* args[]{il.gcTarget(property)};
        return il.ReadValue<float>(getFloat, material, NAN, args);
    }

    bool WriteExposure(UnityIl2CppBridge& il, void* material, float value) const {
        void* args[]{il.gcTarget(property), &value};
        return il.InvokeSetter(setFloat, material, args) && ReadExposure(il, material) == value;
    }

    void Restore(UnityIl2CppBridge& il, Exposure& entry) {
        if (auto* material = il.gcTarget(entry.material); material && ReadExposure(il, material) == 0.f)
            WriteExposure(il, material, entry.original);
        il.gcFree(entry.material);
        entry = {};
    }

    void Resolve(UnityIl2CppBridge& il) {
        attempted = true;
        if (auto* camera = il.FindClass("UnityEngine", "Camera")) {
            getClearFlags = il.classGetMethod(camera, "get_clearFlags", 0);
            setClearFlags = il.classGetMethod(camera, "set_clearFlags", 1);
            getBackgroundColor = il.classGetMethod(camera, "get_backgroundColor", 0);
            setBackgroundColor = il.classGetMethod(camera, "set_backgroundColor", 1);
        }
        auto* settings = il.FindClass("UnityEngine", "RenderSettings");
        auto* material = materialClass = il.FindClass("UnityEngine", "Material");
        if (!settings || !material) return;
        getSceneSky = il.classGetMethod(settings, "get_skybox", 0);
        hasProperty = il.FindMethodWithParams(material, "HasProperty", 1, "String");
        getFloat = il.FindMethodWithParams(material, "GetFloat", 1, "String");
        setFloat = il.FindMethodWithParams(material, "SetFloat", 2, "String", "Single");
        if (getSceneSky && hasProperty && getFloat && setFloat) {
            if (auto* name = il.stringNew("_Exposure")) property = il.gcNew(name, false);
        }
        auto* sky = il.FindClass("UnityEngine", "Skybox");
        auto* go = il.FindClass("UnityEngine", "GameObject");
        if (sky && go) {
            getCameraSky = il.classGetMethod(sky, "get_material", 0);
            getComponent = il.FindMethodWithParams(go, "GetComponent", 1, "System.Type");
            if (getCameraSky && getComponent) {
                if (auto* type = il.typeGetObject(il.classGetType(sky))) skyType = il.gcNew(type, false);
            }
        }
        auto* assembly = GetModuleHandleW(L"GameAssembly.dll");
        if (assembly) {
            auto resolve = reinterpret_cast<void*(*)(const char*)>(GetProcAddress(assembly, "il2cpp_resolve_icall"));
            auto field = reinterpret_cast<void*(*)(void*, const char*)>(GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
            readField = reinterpret_cast<decltype(readField)>(GetProcAddress(assembly, "il2cpp_field_get_value"));
            if (auto* object = il.FindClass("UnityEngine", "Object"); object && field) {
                cachedPointerField = field(object, "m_CachedPtr");
                getInstanceId = il.classGetMethod(object, "GetInstanceID", 0);
            }
            if (resolve) {
                setSceneSkyNative = reinterpret_cast<decltype(setSceneSkyNative)>(
                    resolve("UnityEngine.RenderSettings::set_skybox_Injected"));
                getSceneSkyNative = reinterpret_cast<decltype(getSceneSkyNative)>(
                    resolve("UnityEngine.RenderSettings::get_skybox_Injected"));
                getActiveSceneNative = reinterpret_cast<decltype(getActiveSceneNative)>(
                    resolve("UnityEngine.SceneManagement.SceneManager::GetActiveScene_Injected"));
                setActiveSceneNative = reinterpret_cast<decltype(setActiveSceneNative)>(
                    resolve("UnityEngine.SceneManagement.SceneManager::SetActiveScene_Injected"));
            }
        }
        cloudClass = il.FindClass("VL.Rendering", "VLCloud");
        auto* component = il.FindClass("UnityEngine.Rendering", "VolumeComponent");
        auto* profile = il.FindClass("UnityEngine.Rendering", "VolumeProfile");
        volumeClass = il.FindClass("UnityEngine.Rendering", "Volume");
        if (!assembly || !cloudClass || !component || !profile || !volumeClass) return;
        auto field = reinterpret_cast<void*(*)(void*, const char*)>(GetProcAddress(assembly, "il2cpp_class_get_field_from_name"));
        readField = reinterpret_cast<decltype(readField)>(GetProcAddress(assembly, "il2cpp_field_get_value"));
        writeField = reinterpret_cast<decltype(writeField)>(GetProcAddress(assembly, "il2cpp_field_set_value"));
        objectClass = reinterpret_cast<decltype(objectClass)>(GetProcAddress(assembly, "il2cpp_object_get_class"));
        if (!field || !readField || !writeField || !objectClass) return;
        sharedProfile = field(volumeClass, "sharedProfile");
        profileComponents = field(profile, "components");
        cloudActive = field(component, "active");
        getProfile = il.classGetMethod(volumeClass, "get_profile", 0);
        hasInstanceProfile = il.classGetMethod(volumeClass, "HasInstantiatedProfile", 0);
    }

    void* ReadSceneSky(UnityIl2CppBridge& il) const {
        if (getSceneSky) return il.Invoke(getSceneSky, nullptr);
        if (!getSceneSkyNative || !getInstanceId) return nullptr;
        auto* handle = getSceneSkyNative();
        if (!handle) return nullptr;
        auto* material = il.gcTarget(handle);
        // Unity's UnmarshalUnityObject frees the temporary handle for a null instance.
        if (!material || il.ReadValue<int>(getInstanceId, material) == 0) {
            il.gcFree(handle);
            return nullptr;
        }
        return material;
    }

    void* CachedPointer(void* material) const {
        void* pointer = nullptr;
        if (material && readField && cachedPointerField)
            readField(material, cachedPointerField, &pointer);
        return pointer;
    }

    bool ApplySceneMaterial(UnityIl2CppBridge& il, void* material) {
        if (!setSceneSkyNative || (!getSceneSky && (!getSceneSkyNative || !getInstanceId))) {
            skyStatus = "missing_skybox_binding";
            return false;
        }
        auto* pointer = CachedPointer(material);
        if (!pointer) {
            skyStatus = "missing_material_pointer";
            return false;
        }
        auto* current = ReadSceneSky(il);
        if (CachedPointer(current) == pointer) return true;
        if (!sceneMaterialWritten) {
            previousSceneMaterial = current ? il.gcNew(current, false) : nullptr;
            if (current && !previousSceneMaterial) return false;
            sceneMaterialWritten = true;
        }
        setSceneSkyNative(pointer);
        if (CachedPointer(ReadSceneSky(il)) == pointer) return true;
        skyStatus = "material_write_failed";
        return false;
    }

    void* FindLoadedMaterial(UnityIl2CppBridge& il, std::wstring_view expected) {
        if (!materialClass || !il.mFindResources || !il.mObjectGetName) return nullptr;
        auto* type = il.typeGetObject(il.classGetType(materialClass));
        if (!type) return nullptr;
        void* args[]{type};
        auto* materials = il.Invoke(il.mFindResources, nullptr, args);
        auto* pin = materials ? il.gcNew(materials, true) : nullptr;
        if (!pin) return nullptr;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(materials) + 32);
        void* result = nullptr;
        for (uintptr_t index = 0, count = il.arrayLength(materials); index < count; ++index) {
            auto* material = items[index];
            if (!material || LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, material)) != expected)
                continue;
            if (result && result != material) {
                skyStatus = "loaded_material_ambiguous";
                il.gcFree(pin);
                return nullptr;
            }
            result = material;
        }
        auto* handle = result ? il.gcNew(result, false) : nullptr;
        il.gcFree(pin);
        return handle;
    }

    void* FindSceneMaterial(UnityIl2CppBridge& il, int32_t scene, std::wstring_view expected) {
        if (!getActiveSceneNative || !setActiveSceneNative) {
            skyStatus = "missing_scene_binding";
            return nullptr;
        }
        int32_t original = 0;
        getActiveSceneNative(&original);
        if (!original || (original != scene && !setActiveSceneNative(&scene))) {
            skyStatus = "scene_switch_failed";
            return nullptr;
        }
        auto* material = ReadSceneSky(il);
        auto* handle = material && LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName, material)) == expected
            ? il.gcNew(material, false) : nullptr;
        if (original != scene && !setActiveSceneNative(&original)) {
            if (handle) il.gcFree(handle);
            skyStatus = "scene_restore_failed";
            return nullptr;
        }
        if (!handle) skyStatus = "scene_material_mismatch";
        return handle;
    }

    void* GetStageMaterial(UnityIl2CppBridge& il, int32_t scene, std::wstring_view expected) {
        if (!scene || expected.empty()) {
            skyStatus = "black_for_stage";
            return nullptr;
        }
        if (inspectedScene != scene) {
            inspectedScene = scene;
            skyStatus = "loaded_material_missing";
            stageMaterial = FindLoadedMaterial(il, expected);
            if (stageMaterial) {
                skySource = "loaded_stage_material";
            } else if (std::string_view(skyStatus) == "loaded_material_ambiguous") {
                stageMaterial = FindSceneMaterial(il, scene, expected);
                if (stageMaterial) skySource = "stage_render_settings";
            }
        }
        return stageMaterial ? il.gcTarget(stageMaterial) : nullptr;
    }

    void DisableCloud(UnityIl2CppBridge& il, void* cloud) {
        bool enabled = false;
        readField(cloud, cloudActive, &enabled);
        if (!enabled) return;
        if (std::none_of(clouds.begin(), clouds.end(), [&](void* handle) { return il.gcTarget(handle) == cloud; })) {
            auto* handle = il.gcNew(cloud, false);
            if (!handle) return;
            clouds.push_back(handle);
        }
        enabled = false;
        writeField(cloud, cloudActive, &enabled);
    }

    void HidePhotoClouds(UnityIl2CppBridge& il, int32_t originalScene) {
        if (!sharedProfile || !profileComponents || !cloudActive || !originalScene) return;
        const auto now = GetTickCount64();
        if (now < nextCloudScan) return;
        nextCloudScan = now + 500;
        PhotographyLighting::VisitSceneComponents(il, volumeClass, originalScene, [&](void* volume, void*) {
            void* profile = nullptr;
            if (getProfile && il.ReadBool(hasInstanceProfile, volume))
                profile = il.Invoke(getProfile, volume);
            if (!profile) readField(volume, sharedProfile, &profile);
            if (!profile) return;
            void* list = nullptr;
            readField(profile, profileComponents, &list);
            if (!list) return;
            auto* klass = objectClass(list);
            auto* getCount = il.classGetMethod(klass, "get_Count", 0);
            auto* getItem = il.classGetMethod(klass, "get_Item", 1);
            const int count = std::clamp(il.ReadValue<int>(getCount, list), 0, 128);
            for (int i = 0; i < count; ++i) {
                void* args[]{&i};
                auto* candidate = il.Invoke(getItem, list, args);
                if (candidate && objectClass(candidate) == cloudClass) DisableCloud(il, candidate);
            }
        });
    }

public:
    static std::wstring_view DedicatedMaterial(std::string_view stageId) {
        static constexpr std::pair<std::string_view, std::wstring_view> stages[]{
            {"env_3d_live_all003-00-noon", L"m_sky_night-00"},
            {"env_3d_live_all004-00-noon", L"m_sky_night-00"},
            {"env_3d_live_all006-00-night", L"m_sky_night-00_ex10_rot-150"},
            {"env_3d_live_all008-00-noon", L"m_sky_noon-01"},
            {"env_3d_live_all009-00-noon", L"m_sky_night-00"},
            {"env_3d_live_all011-00-night", L"m_sky_all011-00-night"},
            {"env_3d_live_all012-00-night", L"m_sky_all012-00-night"},
            {"env_3d_live_amao002-00-night", L"m_sky_night-00"},
            {"env_3d_live_audition-00-00-noon", L"m_sky_noon-00"},
            {"env_3d_live_courtyard-00-00-evening", L"m_sky_evening-00_courtyard-live"},
            {"env_3d_live_courtyard-00-00-noon", L"m_sky_noon-00"},
            {"env_3d_live_courtyard-00-01-noon", L"m_sky_noon-10"},
            {"env_3d_live_fktn002-00-noon", L"m_sky_noon-01"},
            {"env_3d_live_hmsz002-00-night", L"m_sky_night-00"},
            {"env_3d_live_hrnm002-00-evening", L"m_sky_evening-00_ex10_rot-070"},
            {"env_3d_live_hski002-00-evening", L"m_sky_evening-00_ex10_rot-070"},
            {"env_3d_live_hume002-00-noon", L"m_sky_noon-01"},
            {"env_3d_live_jsna002-00-evening", L"m_sky_evening-00_ex10_rot-070"},
            {"env_3d_live_kcna002-00-noon", L"m_sky_noon-01"},
            {"env_3d_live_kcna004-00-noon", L"m_sky_night-02"},
            {"env_3d_live_kllj002-00-night", L"m_sky_night-00"},
            {"env_3d_live_rooftop-00-00-noon", L"m_sky_noon-00"},
            {"env_3d_live_schoolgarden-00-00-noon", L"m_sky_noon-00"},
            {"env_3d_live_shro002-00-night", L"m_sky_night-00"},
            {"env_3d_live_ssmk002-00-night", L"m_sky_night-00"},
            {"env_3d_live_ttmr002-00-night", L"m_sky_night-00"},
            {"env_3d_live_ttmr004-00-night", L"m_sky_night-ttmr004"},
            {"env_3d_live_unit001-00-night", L"m_sky_night-00"},
            {"env_3d_live_unit002-00-night", L"m_sky_night-00"},
        };
        for (const auto& [id, material] : stages) if (id == stageId) return material;
        return {};
    }

    const char* SkyStatus() const { return skyStatus; }
    const char* SkySource() const { return skySource; }

    bool Active() const { return active; }
    bool NativeSkyActive() const { return nativeSkyActive; }

    void Apply(UnityIl2CppBridge& il, int32_t originalScene, int32_t nativeScene, std::wstring_view expected, void* output) {
        if (!attempted) Resolve(il);
        auto* main = il.Invoke(il.mCameraMain, nullptr);
        if (output == main) output = nullptr;
        if (cameras[1].handle && il.gcTarget(cameras[1].handle) == main) RestoreCamera(il, cameras[1]);
        if (cameras[0].handle && il.gcTarget(cameras[0].handle) == output) RestoreCamera(il, cameras[0]);
        auto* material = GetStageMaterial(il, nativeScene, expected);
        bool cameraBlack = false;
        nativeSkyActive = false;
        if (material && ApplySceneMaterial(il, material)) {
            const bool mainApplied = ApplyCamera(il, cameras[0], main, skybox);
            const bool outputApplied = ApplyCamera(il, cameras[1], output, skybox);
            nativeSkyActive = output ? outputApplied : mainApplied;
            skyStatus = nativeSkyActive ? "active" : "camera_write_failed";
        }
        if (!nativeSkyActive) {
            const bool mainBlack = ApplyCamera(il, cameras[0], main, solidColor);
            const bool outputBlack = ApplyCamera(il, cameras[1], output, solidColor);
            cameraBlack = output ? outputBlack : mainBlack;
        }
        HidePhotoClouds(il, originalScene);
        active = cameraBlack;
        if (nativeSkyActive) {
            for (auto& entry : exposures) if (entry.material) Restore(il, entry);
            return;
        }
        if (!property) return;
        std::array<void*, 2> materials{il.Invoke(getSceneSky, nullptr), nullptr};
        if (skyType) {
            auto* camera = il.Invoke(il.mCameraMain, nullptr);
            auto* owner = camera ? il.Invoke(il.mComponentGetGo, camera) : nullptr;
            void* args[]{il.gcTarget(skyType)};
            auto* sky = owner ? il.Invoke(getComponent, owner, args) : nullptr;
            if (sky) materials[1] = il.Invoke(getCameraSky, sky);
        }
        if (materials[0] == materials[1]) materials[1] = nullptr;
        for (auto& entry : exposures) {
            if (!entry.material) continue;
            auto* held = il.gcTarget(entry.material);
            if (!held || std::find(materials.begin(), materials.end(), held) == materials.end())
                Restore(il, entry);
        }
        active = false;
        bool confirmed = true;
        for (auto* material : materials) {
            if (!material) continue;
            auto entry = std::find_if(exposures.begin(), exposures.end(), [&](const Exposure& lease) {
                return lease.material && il.gcTarget(lease.material) == material;
            });
            if (entry == exposures.end()) {
                void* args[]{il.gcTarget(property)};
                if (!il.ReadValue<bool>(hasProperty, material, false, args)) {
                    confirmed = false;
                    continue;
                }
                entry = std::find_if(exposures.begin(), exposures.end(), [](const Exposure& lease) { return !lease.material; });
                const auto original = ReadExposure(il, material);
                if (entry == exposures.end() || !std::isfinite(original)) {
                    confirmed = false;
                    continue;
                }
                *entry = {il.gcNew(material, false), original};
            }
            if (!entry->material) {
                confirmed = false;
                continue;
            }
            const auto current = ReadExposure(il, material);
            if (std::isfinite(current) && current != 0.f) entry->original = current;
            const bool darkened = current == 0.f || WriteExposure(il, material, 0.f);
            confirmed &= darkened;
            active |= darkened;
        }
        active = cameraBlack || (active && confirmed);
    }

    void Clear(UnityIl2CppBridge& il) {
        for (auto& camera : cameras) RestoreCamera(il, camera);
        for (auto& entry : exposures) if (entry.material) Restore(il, entry);
        if (sceneMaterialWritten && stageMaterial && CachedPointer(ReadSceneSky(il)) ==
            CachedPointer(il.gcTarget(stageMaterial)))
            setSceneSkyNative(CachedPointer(previousSceneMaterial ? il.gcTarget(previousSceneMaterial) : nullptr));
        if (previousSceneMaterial) il.gcFree(previousSceneMaterial);
        previousSceneMaterial = nullptr;
        sceneMaterialWritten = false;
        if (stageMaterial) il.gcFree(stageMaterial);
        stageMaterial = nullptr;
        inspectedScene = 0;
        nativeSkyActive = false;
        skyStatus = "idle";
        skySource = "none";
        for (auto* handle : clouds) {
            bool enabled = true;
            if (auto* cloud = il.gcTarget(handle)) writeField(cloud, cloudActive, &enabled);
            il.gcFree(handle);
        }
        clouds.clear();
        if (property) il.gcFree(property);
        if (skyType) il.gcFree(skyType);
        property = skyType = nullptr;
        nextCloudScan = 0;
        attempted = active = false;
    }
};

}
