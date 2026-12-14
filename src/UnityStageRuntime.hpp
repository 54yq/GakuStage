#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>

#include "../include/GakuPlugin.h"
#include <array>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <optional>
#include <ranges>
#include <unordered_set>
#include <vector>
#include "NativeOctoDownload.hpp"
#include "StageResources.hpp"
#include "StageVenueSession.hpp"

namespace GakuStage {

struct UnityIl2CppBridge {
    using DomainGetFn = void* (*)();
    using DomainGetAssembliesFn = void** (*)(void* domain, size_t* size);
    using AssemblyGetImageFn = void* (*)(void* assembly);
    using ClassFromNameFn = void* (*)(void* image, const char* namespaze, const char* name);
    using ClassGetMethodFn = void* (*)(void* klass, const char* name, int argsCount);
    using ClassGetMethodsFn = void* (*)(void* klass, void** iter);
    using MethodGetNameFn = const char* (*)(void* method);
    using MethodGetParamCountFn = uint32_t (*)(void* method);
    using MethodGetParamFn = void* (*)(void* method, uint32_t index);
    using TypeGetNameFn = char* (*)(void* type);
    using ClassGetTypeFn = void* (*)(void* klass);
    using TypeGetObjectFn = void* (*)(void* type);
    using RuntimeInvokeFn = void* (*)(void* method, void* obj, void** params, void** exc);
    using StringNewFn = void* (*)(const char* str);
    using GcHandleNewFn = void* (*)(void* obj, bool pinned);
    using GcHandleGetTargetFn = void* (*)(void* handle);
    using GcHandleFreeFn = void (*)(void* handle);
    using ObjectUnboxFn = void* (*)(void* obj);
    using ArrayNewFn = void* (*)(void* klass, uintptr_t length);
    using ArrayLengthFn = uintptr_t (*)(void* arr);
    using ObjectNewFn = void* (*)(void* klass);
    using ObjectGetClassFn = void* (*)(void* obj);
    using ClassGetFieldFromNameFn = void* (*)(void* klass, const char* name);
    using FieldGetValueFn = void (*)(void* obj, void* field, void* value);
    using FieldSetValueFn = void (*)(void* obj, void* field, void* value);

    bool initialized = false;
    bool ready = false;
    std::atomic<DWORD> runtimeThread = 0;

    DomainGetFn domainGet = nullptr;
    DomainGetAssembliesFn domainGetAssemblies = nullptr;
    AssemblyGetImageFn assemblyGetImage = nullptr;
    ClassFromNameFn classFromName = nullptr;
    ClassGetMethodFn classGetMethod = nullptr;
    ClassGetMethodsFn classGetMethods = nullptr;
    MethodGetNameFn methodGetName = nullptr;
    MethodGetParamCountFn methodGetParamCount = nullptr;
    MethodGetParamFn methodGetParam = nullptr;
    TypeGetNameFn typeGetName = nullptr;
    ClassGetTypeFn classGetType = nullptr;
    TypeGetObjectFn typeGetObject = nullptr;
    RuntimeInvokeFn runtimeInvoke = nullptr;
    StringNewFn stringNew = nullptr;
    GcHandleNewFn gcNew = nullptr;
    GcHandleGetTargetFn gcTarget = nullptr;
    GcHandleFreeFn gcFree = nullptr;
    ObjectUnboxFn objectUnbox = nullptr;
    ArrayNewFn arrayNew = nullptr;
    ArrayLengthFn arrayLength = nullptr;
    ObjectNewFn objectNew = nullptr;
    ObjectGetClassFn objectGetClass = nullptr;
    ClassGetFieldFromNameFn classGetFieldFromName = nullptr;
    FieldGetValueFn fieldGetValue = nullptr;
    FieldSetValueFn fieldSetValue = nullptr;

    void* cRenderer = nullptr;
    void* cAssetBundle = nullptr;
    void* mFindResources = nullptr;
    void* mObjectGetName = nullptr;
    void* mLoadFromFileAsync = nullptr;
    void* mLoadFromMemoryAsync = nullptr;
    void* cByte = nullptr;
    void* mGetAssetBundle = nullptr;
    void* mGetAllScenePaths = nullptr;
    void* mUnloadBundle = nullptr;
    void* mIsDone = nullptr;
    void* mLoadSceneAsync = nullptr;
    void* mUnloadSceneAsync = nullptr;
    void* mSceneGetName = nullptr;
    void* mSceneCount = nullptr;
    void* mSceneAt = nullptr;
    void* mGoGetScene = nullptr;
    void* mGoGetLayer = nullptr;
    void* mGoSetLayer = nullptr;
    void* mFindObjectsOfType = nullptr;
    void* mComponentGetGo = nullptr;
    void* mCameraMain = nullptr;
    void* mCameraLayers = nullptr;
    void* mCameraSceneMask = nullptr;
    void* mCameraGetOverride = nullptr;
    void* mCameraSetOverride = nullptr;
    void* mCameraGetOcclusion = nullptr;
    void* mCameraSetOcclusion = nullptr;
    void* mObjectSceneMask = nullptr;
    void* mRendererIsVisible = nullptr;
    void* mPlanes = nullptr;
    void* mTestBounds = nullptr;
    void* mRendererBounds = nullptr;
    void* mRendererGetEnabled = nullptr;
    void* mRendererSetEnabled = nullptr;

    void* FindClass(const char* ns, const char* name) {
        if (!domainGet || !domainGetAssemblies || !assemblyGetImage || !classFromName) return nullptr;
        void* domain = domainGet();
        if (!domain) return nullptr;
        size_t count = 0;
        // IL2CPP metadata lives for the lifetime of this domain. Cache successes
        // only so assemblies loaded after startup can still resolve.
        static thread_local std::unordered_map<std::string,void*> classes;
        static thread_local void* cachedDomain{};
        if (domain != cachedDomain) { classes.clear(); cachedDomain=domain; }
        std::string key = ns ? ns : "";
        key.push_back(':');
        key += name;
        if (auto it=classes.find(key); it!=classes.end()) return it->second;
        void** assemblies = domainGetAssemblies(domain, &count);
        for (size_t i = 0; i < count; ++i) {
            void* img = assemblyGetImage(assemblies[i]);
            if (!img) continue;
            if (void* klass = classFromName(img, ns, name)) { classes.emplace(key,klass); return klass; }
        }
        return nullptr;
    }

    void* FindMethodWithParams(void* klass, const char* name, uint32_t argc, const char* p0Sub = nullptr, const char* p1Sub = nullptr) {
        if (!klass || !classGetMethods || !methodGetName || !methodGetParamCount || !methodGetParam || !typeGetName) {
            return nullptr;
        }
        void* iter = nullptr;
        static thread_local std::unordered_map<std::string,void*> methods;
        std::string key(reinterpret_cast<const char*>(&klass),sizeof(klass));
        key.append(reinterpret_cast<const char*>(&argc),sizeof(argc));
        key.append(name).push_back(0);
        key.append(p0Sub?p0Sub:"").push_back(0);
        key.append(p1Sub?p1Sub:"");
        if(auto it=methods.find(key);it!=methods.end()) return it->second;
        auto matches=[&](void* method,unsigned i,const char* part){
            auto* text=typeGetName(methodGetParam(method,i));
            const bool yes=text && std::strstr(text,part);
            static const auto release=reinterpret_cast<void(*)(void*)>(
                GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"),"il2cpp_free"));
            if(text && release) release(text);
            return yes;
        };
        while (void* method = classGetMethods(klass, &iter)) {
            const char* mName = methodGetName(method);
            if (!mName || std::strcmp(mName, name) != 0) continue;
            if (methodGetParamCount(method) != argc) continue;
            if(p0Sub && (!argc || !matches(method,0,p0Sub))) continue;
            if(p1Sub && argc>=2 && !matches(method,1,p1Sub)) continue;
            methods.emplace(std::move(key),method);
            return method;
        }
        return nullptr;
    }

    bool Resolve() {
        if (initialized) return ready;
        initialized = true;
        HMODULE mod = GetModuleHandleW(L"GameAssembly.dll");
        if (!mod) return false;

        domainGet = reinterpret_cast<DomainGetFn>(GetProcAddress(mod, "il2cpp_domain_get"));
        domainGetAssemblies = reinterpret_cast<DomainGetAssembliesFn>(GetProcAddress(mod, "il2cpp_domain_get_assemblies"));
        assemblyGetImage = reinterpret_cast<AssemblyGetImageFn>(GetProcAddress(mod, "il2cpp_assembly_get_image"));
        classFromName = reinterpret_cast<ClassFromNameFn>(GetProcAddress(mod, "il2cpp_class_from_name"));
        classGetMethod = reinterpret_cast<ClassGetMethodFn>(GetProcAddress(mod, "il2cpp_class_get_method_from_name"));
        classGetMethods = reinterpret_cast<ClassGetMethodsFn>(GetProcAddress(mod, "il2cpp_class_get_methods"));
        methodGetName = reinterpret_cast<MethodGetNameFn>(GetProcAddress(mod, "il2cpp_method_get_name"));
        methodGetParamCount = reinterpret_cast<MethodGetParamCountFn>(GetProcAddress(mod, "il2cpp_method_get_param_count"));
        methodGetParam = reinterpret_cast<MethodGetParamFn>(GetProcAddress(mod, "il2cpp_method_get_param"));
        typeGetName = reinterpret_cast<TypeGetNameFn>(GetProcAddress(mod, "il2cpp_type_get_name"));
        classGetType = reinterpret_cast<ClassGetTypeFn>(GetProcAddress(mod, "il2cpp_class_get_type"));
        typeGetObject = reinterpret_cast<TypeGetObjectFn>(GetProcAddress(mod, "il2cpp_type_get_object"));
        runtimeInvoke = reinterpret_cast<RuntimeInvokeFn>(GetProcAddress(mod, "il2cpp_runtime_invoke"));
        stringNew = reinterpret_cast<StringNewFn>(GetProcAddress(mod, "il2cpp_string_new"));
        gcNew = reinterpret_cast<GcHandleNewFn>(GetProcAddress(mod, "il2cpp_gchandle_new"));
        gcTarget = reinterpret_cast<GcHandleGetTargetFn>(GetProcAddress(mod, "il2cpp_gchandle_get_target"));
        gcFree = reinterpret_cast<GcHandleFreeFn>(GetProcAddress(mod, "il2cpp_gchandle_free"));
        objectUnbox = reinterpret_cast<ObjectUnboxFn>(GetProcAddress(mod, "il2cpp_object_unbox"));
        arrayNew = reinterpret_cast<ArrayNewFn>(GetProcAddress(mod, "il2cpp_array_new"));
        arrayLength = reinterpret_cast<ArrayLengthFn>(GetProcAddress(mod, "il2cpp_array_length"));
        objectNew = reinterpret_cast<ObjectNewFn>(GetProcAddress(mod, "il2cpp_object_new"));
        objectGetClass = reinterpret_cast<ObjectGetClassFn>(GetProcAddress(mod, "il2cpp_object_get_class"));
        classGetFieldFromName = reinterpret_cast<ClassGetFieldFromNameFn>(GetProcAddress(mod, "il2cpp_class_get_field_from_name"));
        fieldGetValue = reinterpret_cast<FieldGetValueFn>(GetProcAddress(mod, "il2cpp_field_get_value"));
        fieldSetValue = reinterpret_cast<FieldSetValueFn>(GetProcAddress(mod, "il2cpp_field_set_value"));

        if (!domainGet || !classFromName || !classGetMethod || !runtimeInvoke || !stringNew || !gcNew || !gcTarget || !gcFree) {
            return false;
        }

        void* cBundle = cAssetBundle = FindClass("UnityEngine", "AssetBundle");
        void* cReq = FindClass("UnityEngine", "AssetBundleCreateRequest");
        void* cAsync = FindClass("UnityEngine", "AsyncOperation");
        void* cSceneMgr = FindClass("UnityEngine.SceneManagement", "SceneManager");
        void* cScene = FindClass("UnityEngine.SceneManagement", "Scene");
        void* cGo = FindClass("UnityEngine", "GameObject");
        void* cObject = FindClass("UnityEngine", "Object");
        void* cComponent = FindClass("UnityEngine", "Component");
        cRenderer = FindClass("UnityEngine", "Renderer");

        if (cBundle) {
            mLoadFromFileAsync = FindMethodWithParams(cBundle, "LoadFromFileAsync", 1, "String");
            mLoadFromMemoryAsync = FindMethodWithParams(cBundle, "LoadFromMemoryAsync", 1, "Byte[]");
            cByte = FindClass("System", "Byte");
            mGetAllScenePaths = classGetMethod(cBundle, "GetAllScenePaths", 0);
            mUnloadBundle = classGetMethod(cBundle, "Unload", 1);
        }
        if (cReq) mGetAssetBundle = classGetMethod(cReq, "get_assetBundle", 0);
        if (cAsync) mIsDone = classGetMethod(cAsync, "get_isDone", 0);
        if (cSceneMgr) {
            mLoadSceneAsync = FindMethodWithParams(cSceneMgr, "LoadSceneAsync", 2, "String", "LoadSceneMode");
            mUnloadSceneAsync = FindMethodWithParams(cSceneMgr, "UnloadSceneAsync", 1, "SceneManagement.Scene");
            mSceneCount = classGetMethod(cSceneMgr, "get_sceneCount", 0);
            mSceneAt = classGetMethod(cSceneMgr, "GetSceneAt", 1);
        }
        if (cScene) {
            mSceneGetName = FindMethodWithParams(cScene, "GetNameInternal", 1, "Int32");
        }
        if (cGo) {
            mGoGetScene = classGetMethod(cGo, "get_scene", 0);
            mGoGetLayer = classGetMethod(cGo, "get_layer", 0);
            mGoSetLayer = classGetMethod(cGo, "set_layer", 1);
        }
        if (cGo) mObjectSceneMask = classGetMethod(cGo, "get_sceneCullingMask", 0);
        if (void* camera = FindClass("UnityEngine", "Camera")) {
            mCameraMain = classGetMethod(camera, "get_main", 0);
            mCameraLayers = classGetMethod(camera, "get_cullingMask", 0);
            mCameraSceneMask = classGetMethod(camera, "get_sceneCullingMask", 0);
            mCameraGetOverride = classGetMethod(camera, "get_overrideSceneCullingMask", 0);
            mCameraSetOverride = classGetMethod(camera, "set_overrideSceneCullingMask", 1);
            mCameraGetOcclusion = classGetMethod(camera, "get_useOcclusionCulling", 0);
            mCameraSetOcclusion = classGetMethod(camera, "set_useOcclusionCulling", 1);
        }
        if (void* geometry = FindClass("UnityEngine", "GeometryUtility")) {
            mPlanes = FindMethodWithParams(geometry, "CalculateFrustumPlanes", 1, "UnityEngine.Camera");
            mTestBounds = FindMethodWithParams(geometry, "TestPlanesAABB", 2, "Plane", "Bounds");
        }
        if (cObject) {
            mFindObjectsOfType = FindMethodWithParams(cObject, "FindObjectsOfType", 2, "Type", "Boolean");
            mObjectGetName = classGetMethod(cObject, "get_name", 0);
        }
        if (void* resources = FindClass("UnityEngine", "Resources")) {
            mFindResources = FindMethodWithParams(resources, "FindObjectsOfTypeAll", 1, "System.Type");
        }
        if (cComponent) mComponentGetGo = classGetMethod(cComponent, "get_gameObject", 0);
        if (cRenderer) {
            mRendererBounds = classGetMethod(cRenderer, "get_bounds", 0);
            mRendererIsVisible = classGetMethod(cRenderer, "get_isVisible", 0);
            mRendererGetEnabled = classGetMethod(cRenderer, "get_enabled", 0);
            mRendererSetEnabled = classGetMethod(cRenderer, "set_enabled", 1);
        }

        ready = mLoadFromFileAsync && mGetAssetBundle && mGetAllScenePaths && mUnloadBundle && mIsDone && mLoadSceneAsync &&
            mUnloadSceneAsync && mSceneGetName && mSceneCount && mSceneAt &&
            objectUnbox && arrayLength && cRenderer && mGoGetScene && mComponentGetGo &&
            mFindObjectsOfType && classGetType && typeGetObject && mRendererGetEnabled && mRendererSetEnabled;
        return ready;
    }

    bool OnRuntimeThread() const {
        const auto thread = runtimeThread.load(std::memory_order_relaxed);
        return !thread || thread == GetCurrentThreadId();
    }

    void* Invoke(void* method, void* obj, void** params = nullptr) {
        if (!method || !runtimeInvoke || !OnRuntimeThread()) return nullptr;
        void* exc = nullptr;
        void* res = runtimeInvoke(method, obj, params, &exc);
        return exc ? nullptr : res;
    }

    bool InvokeSetter(void* method, void* obj, void** params) {
        if (!method || !obj || !runtimeInvoke || !OnRuntimeThread()) return false;
        void* exception = nullptr;
        runtimeInvoke(method, obj, params, &exception);
        return exception == nullptr;
    }

    template<class T>
    T ReadValue(void* method, void* obj, T fallback = {}, void** args = nullptr) {
        void* boxed = Invoke(method, obj, args);
        const void* raw = boxed && objectUnbox ? objectUnbox(boxed) : nullptr;
        T result = fallback;
        if (raw) std::memcpy(&result, raw, sizeof(result));
        return result;
    }

    bool ReadBool(void* method, void* obj) {
        return ReadValue<bool>(method, obj);
    }

    int32_t ReadSceneHandle(void* go) {
        if (!go || !mGoGetScene) return 0;
        void* boxed = Invoke(mGoGetScene, go, nullptr);
        if (!boxed || !objectUnbox) return 0;
        return *reinterpret_cast<int32_t*>(objectUnbox(boxed));
    }
};

// One page-file-backed timeline, never a path in Assets. The offline
// worker writes it before publication. Unity gets its own pinned copy.
struct StageTimelineMemory {
    HANDLE mapping{};
    const void* data{};
    std::wstring tag;
    std::string path, version;
    DWORD size{};
    StageTimelineMemory() = default;
    StageTimelineMemory(const StageTimelineMemory&) = delete;
    StageTimelineMemory& operator=(const StageTimelineMemory&) = delete;
    ~StageTimelineMemory() {
        if (data) UnmapViewOfFile(data);
        if (mapping) CloseHandle(mapping);
    }
    bool Create(const std::filesystem::path& file, const std::string& sha, uint64_t bytes) {
        if (bytes < 256 || bytes > INT32_MAX || sha.size() != 64) return false;
        unsigned char nonce[16]{};
        if (BCryptGenRandom(nullptr, nonce, sizeof nonce, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return false;
        tag = L"Local\\GakuStageTimeline-";
        for (auto v : nonce) {
            tag += L"0123456789abcdef"[v >> 4];
            tag += L"0123456789abcdef"[v & 15];
        }
        size = static_cast<DWORD>(bytes);
        auto utf8 = file.u8string();
        path.assign(utf8.begin(),utf8.end());
        version = sha;
        mapping = CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,size,tag.c_str());
        if (!mapping || GetLastError() == ERROR_ALREADY_EXISTS) return false;
        data = MapViewOfFile(mapping,FILE_MAP_READ,0,0,size);
        return data != nullptr;
    }
    bool Verified() const {
        if (!data || std::memcmp(data,"UnityFS",7)) return false;
        BCRYPT_ALG_HANDLE alg{};
        if (BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
        unsigned char digest[32]{};
        auto status = BCryptHash(alg,nullptr,0,(PUCHAR)data,size,digest,sizeof digest);
        BCryptCloseAlgorithmProvider(alg,0);
        if (status < 0) return false;
        constexpr char digits[]="0123456789abcdef";
        for (size_t i=0;i<32;++i)
            if (version[2*i]!=digits[digest[i]>>4] || version[2*i+1]!=digits[digest[i]&15]) return false;
        return true;
    }
};

struct LiveBundleMountRunner {
    enum class Step { Idle, CheckingCache, Downloading, OpeningBundle, LoadingScene, Active, UnloadingScene, Failed, RemovingRoom, RestoringRoom };
    Step step = Step::Idle;
    void* opHandle = nullptr;
    void* bundleHandle = nullptr;
    std::wstring sceneName;
    int32_t mountedSceneHandle = 0;

    // Only additive scenes owned and unloaded by this runner. Never change
    // EventSystem.current, UI focus, or the photography scene's raycasters.
    static int IsolateStageInput(UnityIl2CppBridge& il, int32_t scene) {
        if (!scene) return -1;
        auto* behaviour = il.FindClass("UnityEngine", "Behaviour");
        if (!behaviour) return -1;
        auto* get = il.classGetMethod(behaviour, "get_enabled", 0);
        auto* set = il.classGetMethod(behaviour, "set_enabled", 1);
        if (!get || !set) return -1;
        int disabled = 0;
        bool incomplete = false;
        for (auto* name : {"BaseRaycaster", "BaseInputModule", "EventSystem"}) {
            auto* type = il.FindClass("UnityEngine.EventSystems", name);
            if (!type) { incomplete = true; continue; }
            bool includeInactive = true;
            void* args[]{il.typeGetObject(il.classGetType(type)), &includeInactive};
            auto* list = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
            auto* pin = list ? il.gcNew(list, true) : nullptr;
            if (!pin) { incomplete = true; continue; }
            auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
            for (uintptr_t i = 0, count = il.arrayLength(list); i < count; ++i) {
                auto* component = items[i];
                auto* go = component ? il.Invoke(il.mComponentGetGo, component) : nullptr;
                if (!go || il.ReadSceneHandle(go) != scene || !il.ReadBool(get, component)) continue;
                bool off = false;
                void* disable[]{&off};
                if (il.InvokeSetter(set, component, disable) && !il.ReadBool(get, component)) ++disabled;
                else incomplete = true;
            }
            il.gcFree(pin);
        }
        return incomplete ? -1 : disabled;
    }
    int32_t expectedBackground = 0;
    int32_t hiddenBackgroundScene = 0;
    bool replaceBackground = true;
    StageVenueSession venue;
    int photographyOwner{};
    bool allowVenueSwap{};

    struct VenueHost {
        LiveBundleMountRunner& runner;
        UnityIl2CppBridge& il;
        int Owner() { return runner.FindScene(il, L"Photography"); }
        int Room() { return runner.FindScene(il, StageVenueSession::roomName); }
        bool Loaded(int id) { return runner.ContainsScene(il, id); }
        void* Method(const char* name, int argc) {
            auto* c = il.FindClass("UnityEngine.SceneManagement", "SceneManager");
            return c ? il.classGetMethod(c, name, argc) : nullptr;
        }
        int Active() { return il.ReadValue<int>(Method("GetActiveScene", 0), nullptr); }
        bool Activate(int id) {
            if (!id || !Loaded(id)) return false;
            if (Active() == id) return true;
            void* args[]{&id};
            return il.ReadValue<bool>(Method("SetActiveScene", 1), nullptr, false, args) && Active() == id;
        }
        bool OnlyEnvironment(int expected) {
            const auto count = il.ReadValue<int>(il.mSceneCount, nullptr);
            if (count <= 0) return false;
            int found{};
            for (int i = 0; i < count; ++i) {
                void* args[]{&i};
                int scene = il.ReadValue<int>(il.mSceneAt, nullptr, 0, args);
                if (!scene) return false;
                void* a[]{&scene};
                const auto name = ReadString(il.Invoke(il.mSceneGetName, nullptr, a));
                if (name.empty()) return false;
                if (!name.starts_with(L"env_3d_")) continue;
                if (found || scene != expected) return false;
                found = scene;
            }
            return found == expected;
        }
        bool Safe(int owner, int background) {
            if (Owner() != owner || Room() != background || !OnlyEnvironment(background) ||
                !Method("GetActiveScene", 0) || !Method("SetActiveScene", 1) ||
                (Active() != background && Active() != owner)) return false;
            auto* app = il.FindClass("UnityEngine", "Application");
            auto* canLoad = app ? il.FindMethodWithParams(app, "CanStreamedLevelBeLoaded", 1, "String") : nullptr;
            void* args[]{il.stringNew("env_3d_adv_danceroom-00-00-night")};
            if (!canLoad || !args[0] || !il.ReadValue<bool>(canLoad, nullptr, false, args)) return false;
            // Reject any room containing an actor or a UI root, including inactive objects.
            for (auto* type : {il.FindClass("Campus.Common", "CampusActorController"),
                               il.FindClass("UnityEngine", "Canvas"),
                               il.FindClass("UnityEngine.EventSystems", "EventSystem"),
                               il.FindClass("UnityEngine", "Camera")}) {
                if (!type) return false;
                bool inactive = true;
                void* search[]{il.typeGetObject(il.classGetType(type)), &inactive};
                auto* list = search[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, search) : nullptr;
                auto* pin = list ? il.gcNew(list, true) : nullptr;
                if (!pin) return false;
                auto** items = reinterpret_cast<void**>(static_cast<char*>(il.gcTarget(pin)) + 32);
                bool safe = true;
                for (uintptr_t i = 0; i < il.arrayLength(list); ++i) {
                    auto* go = il.Invoke(il.mComponentGetGo, items[i]);
                    if (!go || il.ReadSceneHandle(go) == background) { safe = false; break; }
                }
                il.gcFree(pin);
                if (!safe) return false;
            }
            return true;
        }
        bool Keep(void* op) {
            if (!op) return false;
            runner.opHandle = il.gcNew(op, false);
            return runner.opHandle != nullptr;
        }
        bool Remove(int id) {
            void* args[]{&id};
            return Keep(il.Invoke(il.mUnloadSceneAsync, nullptr, args));
        }
        bool Reload() {
            int additive = 1;
            void* args[]{il.stringNew("env_3d_adv_danceroom-00-00-night"), &additive};
            return args[0] && Keep(il.Invoke(il.mLoadSceneAsync, nullptr, args));
        }
    };

    std::array<float, 3> fallbackOffset{};
    bool usedFallbackOffset = false;
    std::vector<void*> hiddenRendererHandles;
    std::vector<void*> stageRendererHandles;
    std::vector<void*> endPausedParticles;
    struct ShotVisibility { void* handle; void* setter; bool restore; };
    std::vector<ShotVisibility> shotHiddenRenderers;
    std::unordered_set<void*> shotHiddenObjects;
    ULONGLONG nextShotRendererScan{};
    bool shotHideRequested{};
    void* cameraHandle = nullptr;
    uint64_t originalCameraMask = 0;
    uint64_t appliedCameraMask = 0;
    bool changedOcclusion = false;
    int visibilitySampleTicks = 0;
    std::string pendingBundlePath;
    bool pendingOctoCache = false;
    struct CachedBundle { std::string path; bool masked; };
    std::unordered_map<std::string, CachedBundle> cachedBundles;
    struct CacheEntry {
        std::string name, relative, sha256;
        uintmax_t size = 0;
        bool masked = false;
    };
    using MissingEntries = std::unordered_map<std::string, CacheEntry>;
    MissingEntries repairEntries;
    struct CacheScan {
        std::unordered_map<std::string, CachedBundle> found;
        MissingEntries missing;
    };
    struct CacheProgress {
        std::atomic_bool searching = false;
        std::atomic_uint64_t scanned = 0;
        std::atomic_uint64_t checked = 0;
    };
    std::shared_ptr<CacheProgress> cacheProgress;
    std::future<CacheScan> cacheScan;
    using RepairCache = std::function<int(bool)>;
    bool repairStarted = false;
    bool repairAttempted = false;
    int repairPercent = 0;
    ULONGLONG repairStartDeadline = 0;

    int DownloadPercent() const {
        if (step != Step::Downloading || wantUnmount || !pendingBundlePath.empty())
            return -1;
        return repairPercent;
    }

    void* cachedMemoryHandle = nullptr;
    bool openingCachedBundle = false;
    bool openingTimelineMemory = false;
    std::shared_ptr<const StageTimelineMemory> timelineMemory;
    std::vector<std::string> dependencies;
    std::vector<void*> dependencyHandles;
    std::vector<void*> borrowedDependencyHandles;
    size_t nextDependency = 0;
    bool openingDependency = false;
    bool wantUnmount = false;
    bool detachAssetsOnExit = false;

    void RequestMount(const std::string& utf8Path, bool preferOctoCache = false,
                      std::shared_ptr<const StageTimelineMemory> memory = {}) {
        timelineMemory = std::move(memory);
        if (step == Step::Idle && !opHandle && !bundleHandle && dependencyHandles.empty())
            detachAssetsOnExit = false;
        pendingBundlePath = utf8Path;
        pendingOctoCache = preferOctoCache;
        wantUnmount = false;
    }

    void RequestUnmount(bool leavingPhotography = false) {
        pendingBundlePath.clear();
        timelineMemory.reset();
        wantUnmount = true;
        detachAssetsOnExit |= leavingPhotography;
    }

    void FreeHandle(UnityIl2CppBridge& il, void*& h) {
        if (h) {
            il.gcFree(h);
            h = nullptr;
        }
    }

    // Compare immediately while the managed string is live. No borrowed view escapes.
    static bool StringEquals(void* value, std::wstring_view expected) {
        if (!value) return false;
        const auto* bytes = static_cast<const char*>(value);
        const int32_t length = *reinterpret_cast<const int32_t*>(bytes + 16);
        return length >= 0 && static_cast<size_t>(length) == expected.size() &&
            std::wstring_view(reinterpret_cast<const wchar_t*>(bytes + 20), expected.size()) == expected;
    }

    static std::wstring ReadString(void* value) {
        if (!value) return {};
        const auto* bytes = static_cast<const char*>(value);
        const int32_t length = *reinterpret_cast<const int32_t*>(bytes + 16);
        return {reinterpret_cast<const wchar_t*>(bytes + 20), static_cast<size_t>(length)};
    }

    int32_t FindScene(UnityIl2CppBridge& il, const std::wstring& path) {
        void* count = il.Invoke(il.mSceneCount, nullptr);
        if (!count || path.empty()) return 0;
        const int32_t length = *static_cast<int32_t*>(il.objectUnbox(count));
        for (int32_t index = 0; index < length; ++index) {
            void* indexArgs[]{&index};
            void* scene = il.Invoke(il.mSceneAt, nullptr, indexArgs);
            if (!scene) continue;
            int32_t handle = *static_cast<int32_t*>(il.objectUnbox(scene));
            void* sceneArgs[]{&handle};
            if (handle && CompareStringOrdinal(
                ReadString(il.Invoke(il.mSceneGetName, nullptr, sceneArgs)).c_str(),
                -1, path.c_str(), -1, TRUE) == CSTR_EQUAL) return handle;
        }
        return 0;
    }

    bool ContainsScene(UnityIl2CppBridge& il, int32_t handle) {
        if (!handle) return false;
        const int32_t length = il.ReadValue<int32_t>(il.mSceneCount, nullptr);
        for (int32_t index = 0; index < length; ++index) {
            void* args[]{&index};
            if (il.ReadValue<int32_t>(il.mSceneAt, nullptr, 0, args) == handle) return true;
        }
        return false;
    }

    void RestoreCamera(UnityIl2CppBridge& il) {
        if (!cameraHandle) return;
        if (void* camera = il.gcTarget(cameraHandle)) {
            if (appliedCameraMask &&
                il.ReadValue<uint64_t>(il.mCameraGetOverride, camera) == appliedCameraMask) {
                void* args[]{&originalCameraMask};
                il.InvokeSetter(il.mCameraSetOverride, camera, args);
            }
            if (changedOcclusion && !il.ReadBool(il.mCameraGetOcclusion, camera)) {
                bool enabled = true;
                void* args[]{&enabled};
                il.InvokeSetter(il.mCameraSetOcclusion, camera, args);
            }
        }
        FreeHandle(il, cameraHandle);
        appliedCameraMask = 0;
        changedOcclusion = false;
    }

    bool PrepareCamera(UnityIl2CppBridge& il, void* camera, uint64_t stageMask) {
        if (!camera) return false;
        cameraHandle = il.gcNew(camera, false);
        if (!cameraHandle) return false;
        const auto sceneMask = il.ReadValue<uint64_t>(il.mCameraSceneMask, camera);
        if (sceneMask && (stageMask & ~sceneMask)) {
            if (!il.mCameraGetOverride) return false;
            originalCameraMask = il.ReadValue<uint64_t>(il.mCameraGetOverride, camera);
            uint64_t requested = sceneMask | stageMask;
            void* args[]{&requested};
            if (!il.InvokeSetter(il.mCameraSetOverride, camera, args)) return false;
            appliedCameraMask = requested;
            if ((il.ReadValue<uint64_t>(il.mCameraSceneMask, camera) & stageMask) != stageMask) return false;
        }
        if (il.ReadBool(il.mCameraGetOcclusion, camera)) {
            bool enabled = false;
            void* args[]{&enabled};
            changedOcclusion = il.InvokeSetter(il.mCameraSetOcclusion, camera, args);
        }
        return true;
    }

    size_t HideStageForShot(UnityIl2CppBridge& il, bool hide, int32_t performanceScene = 0) {
        if (!hide && !shotHideRequested) return 0;
        shotHideRequested = hide;
        if (!hide) {
            for (auto& item : shotHiddenRenderers) {
                void* args[]{&item.restore};
                il.InvokeSetter(item.setter, il.gcTarget(item.handle), args);
                il.gcFree(item.handle);
            }
            shotHiddenRenderers.clear();
            shotHiddenObjects.clear();
            nextShotRendererScan = 0;
            return 0;
        }
        const auto now = GetTickCount64();
        if (now < nextShotRendererScan) return shotHiddenRenderers.size();
        nextShotRendererScan = now + 150;
        auto* readForceOff = il.classGetMethod(il.cRenderer, "get_forceRenderingOff", 0);
        auto* writeForceOff = il.classGetMethod(il.cRenderer, "set_forceRenderingOff", 1);
        bool forceOff = true, disabled = false;
        void* forceArgs[]{&forceOff};
        void* disableArgs[]{&disabled};
        const auto suppress = [&](void* renderer) {
            if (!renderer || shotHiddenObjects.contains(renderer)) return;
            auto* handle = il.gcNew(renderer, false);
            if (!handle) return;
            if (readForceOff && writeForceOff) {
                if (il.ReadBool(readForceOff, renderer)) {
                    il.gcFree(handle);
                    return;
                }
                if (il.InvokeSetter(writeForceOff, renderer, forceArgs) && il.ReadBool(readForceOff, renderer)) {
                    shotHiddenRenderers.push_back({handle, writeForceOff, false});
                    shotHiddenObjects.insert(renderer);
                    return;
                }
            }
            if (il.ReadBool(il.mRendererGetEnabled, renderer) &&
                il.InvokeSetter(il.mRendererSetEnabled, renderer, disableArgs) &&
                !il.ReadValue<bool>(il.mRendererGetEnabled, renderer, true)) {
                shotHiddenRenderers.push_back({handle, il.mRendererSetEnabled, true});
                shotHiddenObjects.insert(renderer);
            } else il.gcFree(handle);
        };
        for (const auto& item : shotHiddenRenderers) {
            if (item.setter == il.mRendererSetEnabled) {
                auto* renderer = il.gcTarget(item.handle);
                if (renderer && il.ReadBool(il.mRendererGetEnabled, renderer))
                    il.InvokeSetter(item.setter, renderer, disableArgs);
            }
        }
        // Mount only records enabled objects. A later lighting cue can activate more renderers.
        bool includeInactive = true;
        auto* transform = il.FindClass("UnityEngine", "Transform");
        auto* gameObject = il.FindClass("UnityEngine", "GameObject");
        auto* getTransform = gameObject ? il.classGetMethod(gameObject, "get_transform", 0) : nullptr;
        auto* getParent = transform ? il.classGetMethod(transform, "get_parent", 0) : nullptr;
        const auto belongsToVenue = [&](void* owner) {
            if (!getTransform || !getParent) return false;
            std::array<std::wstring, 3> branch;
            for (auto* node = il.Invoke(getTransform, owner); node; node = il.Invoke(getParent, node)) {
                branch[2] = std::move(branch[1]);
                branch[1] = std::move(branch[0]);
                branch[0] = ReadString(il.Invoke(il.mObjectGetName, node));
            }
            return branch[0] == L"EquipmentReceiver_jsna-006" || branch[0] == L"livestg-jsna006_liveparts" ||
                (branch[0] == L"Environment" && branch[2].starts_with(L"mdl_env_cmn-parts_live-truss-")) ||
                (branch[0] == L"ParticleSystem" && (branch[1] == L"flare_shine" || branch[1] == L"flame_mushroom" ||
                    branch[1] == L"smoke" || branch[1] == L"stage_dust" || branch[1] == L"shock_ring"));
        };
        void* findArgs[]{il.typeGetObject(il.classGetType(il.cRenderer)), &includeInactive};
        auto* list = findArgs[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, findArgs) : nullptr;
        auto* pin = list ? il.gcNew(list, true) : nullptr;
        if (pin) {
            auto** items = reinterpret_cast<void**>(static_cast<char*>(list) + 32);
            for (uintptr_t i = 0, count = il.arrayLength(list); i < count; ++i) {
                if (shotHiddenObjects.contains(items[i])) continue;
                auto* owner = items[i] ? il.Invoke(il.mComponentGetGo, items[i]) : nullptr;
                if (!owner) continue;
                const auto scene = il.ReadSceneHandle(owner);
                if (scene == mountedSceneHandle || (performanceScene && scene == performanceScene && belongsToVenue(owner)))
                    suppress(items[i]);
            }
            il.gcFree(pin);
        }
        if (shotHiddenRenderers.empty())
            for (auto* handle : stageRendererHandles) suppress(il.gcTarget(handle));
        return shotHiddenRenderers.size();
    }

    void RestorePhotoBackground(UnityIl2CppBridge& il, GakuLogService* log = nullptr) {
        HideStageForShot(il, false);
        RestoreCamera(il);
        for (void*& handle : stageRendererHandles) FreeHandle(il, handle);
        stageRendererHandles.clear();
        visibilitySampleTicks = 0;
        hiddenBackgroundScene = 0;
        if (hiddenRendererHandles.empty()) return;
        size_t restored = 0;
        if (il.mRendererSetEnabled) {
            bool on = true;
            void* args[]{&on};
            for (void*& h : hiddenRendererHandles) {
                if (void* r = il.gcTarget(h)) {
                    il.Invoke(il.mRendererSetEnabled, r, args);
                    ++restored;
                }
                FreeHandle(il, h);
            }
        } else {
            for (void*& h : hiddenRendererHandles) FreeHandle(il, h);
        }
        hiddenRendererHandles.clear();
        if (log && log->write) {
            std::string msg = "[GakuStage] Restored native photo background renderers=" + std::to_string(restored);
            log->write(log->context, GAKU_LOG_INFO, msg.c_str());
        }
    }

    static bool TranslateSceneRoots(UnityIl2CppBridge& il, int32_t scene, const std::array<float, 3>& offset) {
        auto* go = il.FindClass("UnityEngine", "GameObject");
        auto* transform = il.FindClass("UnityEngine", "Transform");
        if (!go || !transform) return false;
        auto* getTransform = il.classGetMethod(go, "get_transform", 0);
        auto* getParent = il.classGetMethod(transform, "get_parent", 0);
        auto* getPosition = il.classGetMethod(transform, "get_position", 0);
        auto* setPosition = il.classGetMethod(transform, "set_position", 1);
        if (!getTransform || !getParent || !getPosition || !setPosition) return false;
        bool inactive = true;
        void* args[]{il.typeGetObject(il.classGetType(go)), &inactive};
        if (!args[0]) return false;
        auto* array = il.Invoke(il.mFindObjectsOfType, nullptr, args);
        void* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return false;
        size_t roots = 0, moved = 0;
        auto** objects = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        for (uintptr_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            auto* object = objects[i];
            if (!object || il.ReadSceneHandle(object) != scene) continue;
            auto* root = il.Invoke(getTransform, object);
            if (!root || il.Invoke(getParent, root)) continue;
            ++roots;
            auto position = il.ReadValue<std::array<float, 3>>(getPosition, root);
            for (size_t axis = 0; axis < position.size(); ++axis) position[axis] += offset[axis];
            void* setArgs[]{position.data()};
            if (il.InvokeSetter(setPosition, root, setArgs)) ++moved;
        }
        il.gcFree(pin);
        return roots && roots == moved;
    }

    bool HidePhotoBackground(UnityIl2CppBridge& il, GakuLogService* log = nullptr) {
        // Identify native photography background scene handle (typically env_3d_* and != mountedSceneHandle).
        int32_t bgSceneHandle = 0;
        void* boxedCount = il.Invoke(il.mSceneCount, nullptr, nullptr);
        int32_t count = (boxedCount && il.objectUnbox) ? *reinterpret_cast<int32_t*>(il.objectUnbox(boxedCount)) : 0;
        for (int32_t i = 0; i < count; ++i) {
            void* idxArgs[]{&i};
            void* boxedScene = il.Invoke(il.mSceneAt, nullptr, idxArgs);
            if (!boxedScene || !il.objectUnbox) continue;
            int32_t handle = *reinterpret_cast<int32_t*>(il.objectUnbox(boxedScene));
            if (handle == mountedSceneHandle || (expectedBackground && handle != expectedBackground)) continue;
            void* sceneArgs[]{&handle};
            void* nameObj = il.Invoke(il.mSceneGetName, nullptr, sceneArgs);
            if (ReadString(nameObj).starts_with(L"env_3d_")) {
                bgSceneHandle = handle;
                break;
            }
        }
        if (!bgSceneHandle) return false;

        void* typeObj = il.typeGetObject(il.classGetType(il.cRenderer));
        if (!typeObj) return false;
        bool includeInactive = false;
        void* findArgs[]{typeObj, &includeInactive};
        void* arr = il.Invoke(il.mFindObjectsOfType, nullptr, findArgs);
        if (!arr) return false;
        void* arrPin = il.gcNew(arr, true);
        if (!arrPin) return false;
        const uintptr_t len = il.arrayLength(arr);
        auto** renderers = reinterpret_cast<void**>(static_cast<char*>(arr) + 32);
        void* camera = il.Invoke(il.mCameraMain, nullptr);
        const auto cameraLayers = camera ? il.ReadValue<uint32_t>(il.mCameraLayers, camera) : 0;
        std::array<unsigned, 32> nativeLayers{};
        std::vector<void*> backgroundRenderers;
        std::vector<void*> stageRenderers;
        uint64_t stageMask = 0;
        for (uintptr_t i = 0; i < len; ++i) {
            void* renderer = renderers[i];
            if (!renderer || !il.ReadBool(il.mRendererGetEnabled, renderer)) continue;
            void* go = il.Invoke(il.mComponentGetGo, renderer);
            const int32_t scene = il.ReadSceneHandle(go);
            if (scene == mountedSceneHandle) {
                stageRenderers.push_back(renderer);
                stageMask |= il.ReadValue<uint64_t>(il.mObjectSceneMask, go);
            }
            if (scene != bgSceneHandle) continue;
            backgroundRenderers.push_back(renderer);
            const int32_t layer = il.ReadValue<int32_t>(il.mGoGetLayer, go, -1);
            if (layer >= 0 && layer < 32 && (cameraLayers & (uint32_t{1} << layer))) ++nativeLayers[layer];
        }
        const auto preferred = std::max_element(nativeLayers.begin(), nativeLayers.end());
        int32_t nativeLayer = *preferred ? static_cast<int32_t>(preferred - nativeLayers.begin()) : -1;
        if (stageRenderers.empty() || backgroundRenderers.empty() || nativeLayer < 0 ||
            !PrepareCamera(il, camera, stageMask)) {
            FreeHandle(il, arrPin);
            RestoreCamera(il);
            return false;
        }

        size_t admittedLayers = 0;
        size_t relayered = 0;
        size_t frustumHits = 0;
        usedFallbackOffset = false;
        void* cameraArgs[]{camera};
        void* planes = il.Invoke(il.mPlanes, nullptr, cameraArgs);
        void* planesHandle = planes ? il.gcNew(planes, false) : nullptr;
        const bool frustumKnown = planesHandle && il.mRendererBounds && il.mTestBounds;
        const auto inFrustum = [&](void* renderer) {
            auto bounds = il.ReadValue<std::array<float, 6>>(il.mRendererBounds, renderer);
            void* args[]{il.gcTarget(planesHandle), bounds.data()};
            return args[0] && il.ReadValue<bool>(il.mTestBounds, nullptr, false, args);
        };
        for (void* renderer : stageRenderers) {
            void* go = il.Invoke(il.mComponentGetGo, renderer);
            const int32_t layer = il.ReadValue<int32_t>(il.mGoGetLayer, go, -1);
            if (layer >= 0 && layer < 32 && (cameraLayers & (uint32_t{1} << layer))) {
                ++admittedLayers;
            } else {
                void* args[]{&nativeLayer};
                if (!il.InvokeSetter(il.mGoSetLayer, go, args)) continue;
                ++relayered;
            }
            if (frustumKnown && inFrustum(renderer)) ++frustumHits;
        }
        if (frustumKnown && !frustumHits && fallbackOffset != std::array<float, 3>{} &&
            TranslateSceneRoots(il, mountedSceneHandle, fallbackOffset)) {
            usedFallbackOffset = true;
            frustumHits = std::count_if(stageRenderers.begin(), stageRenderers.end(), inFrustum);
        }
        FreeHandle(il, planesHandle);
        if (log && log->write) {
            const auto message = "[GakuStage] Camera visibility: stage_renderers=" + std::to_string(stageRenderers.size()) +
                " layer_admitted=" + std::to_string(admittedLayers + relayered) +
                " camera_layers=" + std::to_string(cameraLayers) +
                " scene_mask=" + std::to_string(il.ReadValue<uint64_t>(il.mCameraSceneMask, camera)) +
                " stage_mask=" + std::to_string(stageMask) +
                " occlusion_disabled=" + std::to_string(changedOcclusion) +
                " actor_aligned=" + std::to_string(usedFallbackOffset) +
                " frustum_hits=" + (frustumKnown ? std::to_string(frustumHits) : "unknown");
            log->write(log->context, GAKU_LOG_INFO, message.c_str());
        }
        if (admittedLayers + relayered == 0 || (frustumKnown && frustumHits == 0)) {
            FreeHandle(il, arrPin);
            RestoreCamera(il);
            return false;
        }
        for (void* renderer : stageRenderers) {
            if (void* handle = il.gcNew(renderer, false)) stageRendererHandles.push_back(handle);
        }
        visibilitySampleTicks = 12;
        bool off = false;
        void* offArgs[]{&off};
        for (void* renderer : backgroundRenderers) {
            if (void* handle = il.gcNew(renderer, false)) {
                if (il.InvokeSetter(il.mRendererSetEnabled, renderer, offArgs)) {
                    hiddenRendererHandles.push_back(handle);
                } else {
                    FreeHandle(il, handle);
                }
            }
        }
        FreeHandle(il, arrPin);
        if (log && log->write) {
            std::string msg = "[GakuStage] Hid native photo background scene=" + std::to_string(bgSceneHandle) +
                              " renderers=" + std::to_string(hiddenRendererHandles.size()) +
                              " nativeLayer=" + std::to_string(nativeLayer) +
                              " relayered=" + std::to_string(relayered);
            log->write(log->context, GAKU_LOG_INFO, msg.c_str());
        }
        if (hiddenRendererHandles.empty()) return false;
        hiddenBackgroundScene = bgSceneHandle;
        return true;
    }

    bool OpenFile(UnityIl2CppBridge& il, const std::string& path) {
        void* args[]{il.stringNew(path.c_str())};
        if (!args[0]) return false;
        if (void* request = il.Invoke(il.mLoadFromFileAsync, nullptr, args)) {
            opHandle = il.gcNew(request, false);
        }
        return opHandle != nullptr;
    }

    template<class Visitor>
    void VisitLoadedBundles(UnityIl2CppBridge& il, Visitor visit) {
        if (!il.mFindResources || !il.mObjectGetName) return;
        auto type = il.typeGetObject(il.classGetType(il.cAssetBundle));
        if (!type) return;
        void* args[]{type};
        void* bundles = il.Invoke(il.mFindResources, nullptr, args);
        if (!bundles) return;
        void* pin = il.gcNew(bundles, true);
        if (!pin) return;
        auto** items = reinterpret_cast<void**>(static_cast<char*>(bundles) + 32);
        const auto count = il.arrayLength(bundles);
        for (uintptr_t index = 0; index < count; ++index) {
            if (items[index] && !visit(items[index], ReadString(il.Invoke(il.mObjectGetName, items[index]))))
                break;
        }
        FreeHandle(il, pin);
    }

    void* FindLoadedBundle(UnityIl2CppBridge& il, const std::string& path) {
        const auto name = std::filesystem::path(std::u8string(path.begin(), path.end())).stem().wstring();
        void* found = nullptr;
        VisitLoadedBundles(il, [&](void* item, const std::wstring& loadedName) {
            if (loadedName != name) return true;
            found = item;
            return false;
        });
        return found;
    }

    static bool VerifyOctoFile(const std::filesystem::path& file, uintmax_t size,
                               std::string_view expectedHash, bool masked) {
        std::error_code ec;
        if (expectedHash.size() != 64 || std::filesystem::file_size(file, ec) != size || ec)
            return false;
        std::ifstream stream(file, std::ios::binary);
        std::array<char, 65536> buffer{};
        if (!stream.read(buffer.data(), 7)) return false;
        const bool plain = std::memcmp(buffer.data(), "UnityFS", 7) == 0;
        if (plain == masked) return false;
        stream.seekg(0);

        BCRYPT_ALG_HANDLE algorithm = nullptr;
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
            return false;
        const auto close = [](void* handle) { BCryptCloseAlgorithmProvider(handle, 0); };
        const std::unique_ptr<void, decltype(close)> provider(algorithm, close);

        BCRYPT_HASH_HANDLE hash = nullptr;
        if (BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) < 0)
            return false;
        const std::unique_ptr<void, decltype(&BCryptDestroyHash)> hashing(hash, BCryptDestroyHash);
        while (stream) {
            stream.read(buffer.data(), buffer.size());
            const auto count = static_cast<ULONG>(stream.gcount());
            if (count && BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), count, 0) < 0)
                return false;
        }
        std::array<UCHAR, 32> result{};
        if (!stream.eof() || stream.bad() || BCryptFinishHash(hash, result.data(), static_cast<ULONG>(result.size()), 0) < 0)
            return false;
        constexpr char digits[] = "0123456789abcdef";
        for (size_t i = 0; i < result.size(); ++i)
            if (expectedHash[2 * i] != digits[result[i] >> 4] ||
                expectedHash[2 * i + 1] != digits[result[i] & 15]) return false;
        return true;
    }

    struct OctoCacheLookup {
        OctoCacheLookup(std::filesystem::path cacheRoot, std::filesystem::path repairedRoot,
                        CacheProgress* status = nullptr)
            : root(std::move(cacheRoot)), repaired(std::move(repairedRoot)), progress(status) {}

        static bool HasNativeMetadata(const std::filesystem::path& file) {
            std::error_code ec;
            if (std::filesystem::file_size(file.parent_path() / L".meta", ec) != 8 || ec) return false;
            std::filesystem::directory_iterator entry(file.parent_path(), ec), end;
            unsigned count = 0;
            while (!ec && entry != end && count < 3) {
                if (entry->is_regular_file(ec)) ++count;
                if (!ec) entry.increment(ec);
            }
            return !ec && count == 2;
        }

        std::filesystem::path Find(const std::string& relative, uintmax_t size,
                                   const std::string& hash, bool masked, bool nativeOnly = false, bool searchLibrary = false) {
            const auto valid = [&](const auto& file) {
                return (!nativeOnly || HasNativeMetadata(file)) && VerifyOctoFile(file, size, hash, masked);
            };
            const auto path = root / relative;
            if (valid(path)) return path;
            const auto flat = root / (L"A" + path.filename().wstring());
            if (!nativeOnly && VerifyOctoFile(flat, size, hash, masked)) return flat;
            if (!nativeOnly && !repaired.empty()) {
                const auto retained = repaired / relative;
                if (VerifyOctoFile(retained, size, hash, masked)) return retained;
            }

            // Recursive discovery is reserved for an explicit whole-library check.
            if (!searchLibrary) return {};
            const auto key = CacheKey(path.filename().wstring());
            if (key.empty()) return {};
            if (!index) IndexCache();
            const auto matches = index->candidates.equal_range(key);
            for (auto match = matches.first; match != matches.second; ++match) {
                const auto& candidate = match->second;
                if (candidate != path && candidate != flat && valid(candidate)) return candidate;
            }
            return {};
        }

    private:
        struct CacheIndex {
            std::filesystem::path root;
            ULONGLONG completedAt = 0;
            std::unordered_multimap<std::wstring, std::filesystem::path> candidates;
        };

        static std::wstring CacheKey(std::wstring filename) {
            if (filename.size() == 33 && (filename.front() == L'A' || filename.front() == L'a'))
                filename.erase(0, 1);
            if (filename.size() != 32 ||
                filename.find_first_not_of(L"0123456789abcdefABCDEF") != std::wstring::npos) return {};
            for (auto& digit : filename) {
                if (digit >= L'A' && digit <= L'F') digit += L'a' - L'A';
            }
            return filename;
        }

        void IndexCache() {
            if (progress) {
                progress->scanned = 0;
                progress->searching = true;
            }
            // A mount and the repair it starts may check the same cache in quick
            // succession. Share the directory snapshot; verify file bytes on use.
            static std::mutex indexMutex;
            static std::shared_ptr<const CacheIndex> shared;
            std::lock_guard lock(indexMutex);
            if (shared && shared->root == root && GetTickCount64() - shared->completedAt < 120000) {
                index = shared;
                if (progress) progress->searching = false;
                return;
            }
            auto scanned = std::make_shared<CacheIndex>();
            scanned->root = root;
            std::error_code ec;
            std::filesystem::recursive_directory_iterator entry(
                root, std::filesystem::directory_options::skip_permission_denied, ec);
            const std::filesystem::recursive_directory_iterator end;
            while (!ec && entry != end) {
                if (progress) ++progress->scanned;
                const auto& path = entry->path();
                const auto attributes = GetFileAttributesW(path.c_str());
                if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    entry.disable_recursion_pending();
                } else if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    auto key = CacheKey(path.filename().wstring());
                    if (!key.empty()) scanned->candidates.emplace(std::move(key), path);
                }
                entry.increment(ec);
            }
            scanned->completedAt = GetTickCount64();
            index = scanned;
            if (!ec) shared = std::move(scanned);
            if (progress) progress->searching = false;
        }

        std::filesystem::path root;
        std::filesystem::path repaired;
        CacheProgress* progress;
        std::shared_ptr<const CacheIndex> index;
    };

    static CacheScan ScanOctoCache(const std::filesystem::path& bundlePath,
                                   const std::unordered_set<std::wstring>& needed,
                                   const std::shared_ptr<CacheProgress>& progress) {
        CacheScan result;
        auto index = bundlePath;
        index += L".octo.tsv";
        std::string indexText;
        if (!stageResources.Read(index,indexText) && stageResources.Has(index))
            throw std::runtime_error("Invalid Stage dependency index");
        std::istringstream input(std::move(indexText));
        const auto assets = bundlePath.parent_path();
        const auto dataRoot = assets.parent_path();
        const auto plugins = assets.filename() == L"Assets" && dataRoot.filename() == L"GakuStage"
            ? dataRoot.parent_path() : dataRoot;
        const auto gameRoot = plugins.parent_path().parent_path();
        OctoCacheLookup cache(gameRoot / L"octo" / L"v1" / L"400",
                              plugins / L"GakuStage" / L"OctoCache", progress.get());
        for (std::string line; std::getline(input, line);) {
            std::string name, relative, hash, extra;
            uintmax_t size = 0;
            std::istringstream fields(line);
            if (!(fields >> name >> relative >> size >> hash) || (fields >> extra)) continue;
            const bool local = relative.starts_with("local:");
            if (local) relative.erase(0, 6);
            const bool masked = relative.starts_with("masked:");
            if (masked) relative.erase(0, 7);
            if (relative.empty() || relative.front() == '/' ||
                relative.find_first_not_of("0123456789abcdefABCDEF/") != std::string::npos)
                continue;
            const auto filename = std::filesystem::path(name);
            if (filename != filename.filename() || filename.extension() != L".bundle") continue;
            if (local && (relative.size() != 32 || relative.find('/') != std::string::npos)) continue;
            if (!needed.contains(filename.wstring()) || result.found.contains(name)) continue;
            const auto candidate = local ? assets / L"OctoRaw" / L"raw" / relative
                : cache.Find(relative, size, hash, masked);
            ++progress->checked;
            if (local ? VerifyOctoFile(candidate, size, hash, masked) : !candidate.empty()) {
                const auto path = candidate.u8string();
                result.found.emplace(name, CachedBundle{std::string(path.begin(), path.end()), masked});
                continue;
            }
            std::error_code ec;
            if (local || std::filesystem::is_regular_file(assets / filename, ec) ||
                size == 0 || size > INT32_MAX)
                continue;
            result.missing.try_emplace(name, CacheEntry{name, relative, hash, size, masked});
        }
        std::erase_if(result.missing, [&](const auto& pair) { return result.found.contains(pair.first); });
        return result;
    }

    bool BeginOctoScan(UnityIl2CppBridge& il) {
        std::unordered_set<std::wstring> loaded;
        if (dependencies.size() > 1) {
            VisitLoadedBundles(il, [&](void*, std::wstring name) {
                loaded.insert(std::move(name));
                return true;
            });
        }
        std::unordered_set<std::wstring> needed;
        for (size_t i = 0; i < dependencies.size(); ++i) {
            const auto& dependency = dependencies[i];
            const std::filesystem::path file(std::u8string(dependency.begin(), dependency.end()));
            if (i + 1 < dependencies.size() && loaded.contains(file.stem().wstring())) continue;
            if (!repairAttempted || repairEntries.contains(file.filename().string()))
                needed.insert(file.filename().wstring());
        }
        const auto& path = dependencies.back();
        try {
            cacheProgress = std::make_shared<CacheProgress>();
            cacheScan = std::async(std::launch::async, &ScanOctoCache,
                std::filesystem::path(std::u8string(path.begin(), path.end())), std::move(needed), cacheProgress);
        } catch (...) {
            return false;
        }
        step = Step::CheckingCache;
        return true;
    }

    bool OpenMaskedBundle(UnityIl2CppBridge& il, const std::string& path, std::string_view assetName,
                          void** immediateBundle = nullptr) {
        if (!il.arrayNew || !il.cByte || !il.mLoadFromMemoryAsync || assetName.empty()) return false;
        const auto file = std::filesystem::path(std::u8string(path.begin(), path.end()));
        std::ifstream stream(file, std::ios::binary | std::ios::ate);
        const auto size = stream.tellg();
        if (size < 256 || size > INT32_MAX) return false;
        std::vector<uint8_t> mask(assetName.size() * 2);
        for (size_t i = 0; i < assetName.size(); ++i) {
            const auto value = static_cast<uint8_t>(assetName[i]);
            mask[i * 2] = value;
            mask[mask.size() - 1 - i * 2] = static_cast<uint8_t>(~value);
        }
        uint8_t seed = 0x9b;
        for (auto value : mask) seed = static_cast<uint8_t>(((seed & 1) << 7) | (seed >> 1)) ^ value;

        auto* bytes = il.arrayNew(il.cByte, static_cast<uintptr_t>(size));
        cachedMemoryHandle = bytes ? il.gcNew(bytes, true) : nullptr;
        if (!cachedMemoryHandle) return false;
        auto* data = static_cast<char*>(bytes) + 32;
        stream.seekg(0);
        if (stream.read(data, static_cast<std::streamsize>(size))) {
            for (size_t i = 0; i < 256; ++i) data[i] ^= mask[i % mask.size()] ^ seed;
            if (!std::memcmp(data, "UnityFS", 7)) {
                void* args[]{bytes};
                if (immediateBundle) {
                    auto* load = il.FindMethodWithParams(il.cAssetBundle, "LoadFromMemory", 1, "Byte[]");
                    *immediateBundle = il.Invoke(load, nullptr, args);
                } else if (auto* request = il.Invoke(il.mLoadFromMemoryAsync, nullptr, args)) {
                    opHandle = il.gcNew(request, false);
                }
            }
        }
        if (!opHandle) FreeHandle(il, cachedMemoryHandle);
        return immediateBundle ? *immediateBundle != nullptr : opHandle != nullptr;
    }

    bool OpenNextBundle(UnityIl2CppBridge& il) {
        while (nextDependency + 1 < dependencies.size()) {
            auto* loaded = FindLoadedBundle(il, dependencies[nextDependency]);
            auto* handle = loaded ? il.gcNew(loaded, false) : nullptr;
            if (!handle) break;
            borrowedDependencyHandles.push_back(handle);
            ++nextDependency;
        }
        openingDependency = nextDependency + 1 < dependencies.size();
        const auto& path = dependencies[nextDependency++];
        if (!openingDependency && timelineMemory && timelineMemory->path == path) {
            if (!il.arrayNew || !il.cByte || !il.mLoadFromMemoryAsync) return false;
            auto* bytes = il.arrayNew(il.cByte, timelineMemory->size);
            cachedMemoryHandle = bytes ? il.gcNew(bytes,true) : nullptr;
            if (!cachedMemoryHandle) return false;
            std::memcpy(static_cast<char*>(bytes)+32,timelineMemory->data,timelineMemory->size);
            void* args[]{bytes};
            auto* request = il.Invoke(il.mLoadFromMemoryAsync,nullptr,args);
            opHandle = request ? il.gcNew(request,false) : nullptr;
            if (!opHandle) FreeHandle(il,cachedMemoryHandle);
            openingTimelineMemory = opHandle != nullptr;
            timelineMemory.reset();
            return openingTimelineMemory;
        }
        const auto name = std::filesystem::path(std::u8string(path.begin(), path.end())).filename().u8string();
        const auto cached = cachedBundles.find(std::string(name.begin(), name.end()));
        openingCachedBundle = cached != cachedBundles.end() &&
            (cached->second.masked ? OpenMaskedBundle(il, cached->second.path,
                 std::filesystem::path(name).stem().string()) : OpenFile(il, cached->second.path));
        return openingCachedBundle || OpenFile(il, path);
    }

    std::vector<void*> AssetLookupDependencies() const {
        auto handles = dependencyHandles;
        handles.insert(handles.end(), borrowedDependencyHandles.begin(), borrowedDependencyHandles.end());
        return handles;
    }

    size_t ReleaseBundleContainers(UnityIl2CppBridge& il, bool unloadAssets) {
        for (void*& handle : borrowedDependencyHandles) FreeHandle(il, handle);
        borrowedDependencyHandles.clear();
        size_t released = 0;
        const auto release = [&](void*& handle) {
            if (!handle) return;
            void* args[]{&unloadAssets};
            il.Invoke(il.mUnloadBundle, il.gcTarget(handle), args);
            FreeHandle(il, handle);
            ++released;
        };
        release(bundleHandle);
        for (auto it = dependencyHandles.rbegin(); it != dependencyHandles.rend(); ++it) release(*it);
        dependencyHandles.clear();
        return released;
    }

    static SIZE_T ProcessPrivateBytes() {
        PROCESS_MEMORY_COUNTERS_EX memory{};
        memory.cb = sizeof(memory);
        return K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                       sizeof(memory)) ? memory.PrivateUsage : 0;
    }

    void PauseEndParticles(UnityIl2CppBridge& il) {
        if (!mountedSceneHandle || !il.mFindObjectsOfType || !endPausedParticles.empty()) return;
        auto* klass = il.FindClass("UnityEngine", "ParticleSystem");
        if (!klass) return;
        auto* pause = il.FindMethodWithParams(klass, "Pause", 1, "System.Boolean");
        auto* playing = il.classGetMethod(klass, "get_isPlaying", 0);
        auto* type = il.typeGetObject(il.classGetType(klass));
        if (!pause || !playing || !type) return;
        bool includeInactive = false;
        void* args[]{type, &includeInactive};
        auto* array = il.Invoke(il.mFindObjectsOfType, nullptr, args);
        auto* pin = array ? il.gcNew(array, true) : nullptr;
        if (!pin) return;
        auto** particles = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
        bool includeChildren = false;
        void* pauseArgs[]{&includeChildren};
        for (size_t i = 0, count = il.arrayLength(array); i < count; ++i) {
            auto* particle = particles[i];
            auto* go = particle ? il.Invoke(il.mComponentGetGo, particle) : nullptr;
            if (!go || il.ReadSceneHandle(go) != mountedSceneHandle || !il.ReadBool(playing, particle)) continue;
            auto* handle = il.gcNew(particle, false);
            if (!handle) continue;
            if (il.InvokeSetter(pause, particle, pauseArgs)) endPausedParticles.push_back(handle);
            else il.gcFree(handle);
        }
        il.gcFree(pin);
    }

    void ResumeEndParticles(UnityIl2CppBridge& il) {
        if (endPausedParticles.empty()) return;
        auto* klass = il.FindClass("UnityEngine", "ParticleSystem");
        auto* play = il.FindMethodWithParams(klass, "Play", 1, "System.Boolean");
        bool includeChildren = false;
        void* args[]{&includeChildren};
        for (auto* handle : endPausedParticles) {
            auto* particle = il.gcTarget(handle);
            if (play && particle) il.InvokeSetter(play, particle, args);
            il.gcFree(handle);
        }
        endPausedParticles.clear();
    }

    void ReleaseEndParticles(UnityIl2CppBridge& il) {
        for (auto* handle : endPausedParticles) il.gcFree(handle);
        endPausedParticles.clear();
    }

    void ReleaseBundle(UnityIl2CppBridge& il, GakuLogService* log) {
        ReleaseEndParticles(il);
        const bool unloadAssets = !detachAssetsOnExit;
        const bool measure = log && log->write && (bundleHandle || !dependencyHandles.empty());
        const auto before = measure ? ProcessPrivateBytes() : 0;
        const auto released = ReleaseBundleContainers(il, unloadAssets);
        if (measure && released) {
            const auto after = ProcessPrivateBytes();
            const auto scene = std::filesystem::path(sceneName).u8string();
            const auto message = "[GakuStage] Bundle unload scene=" + std::string(scene.begin(), scene.end()) +
                " ownedBundles=" + std::to_string(released) + " unloadAssets=" + (unloadAssets ? "1" : "0") +
                " privateBytesBefore=" + std::to_string(before) + " privateBytesAfter=" + std::to_string(after);
            log->write(log->context, GAKU_LOG_INFO, message.c_str());
        }
        dependencies.clear();
        cachedBundles.clear();
        repairEntries.clear();
        repairStarted = false;
        repairAttempted = false;
        repairPercent = 0;
        repairStartDeadline = 0;
        openingCachedBundle = false;
        nextDependency = 0;
        sceneName.clear();
        detachAssetsOnExit = false;
    }

    void DetachForPhotographyExit(UnityIl2CppBridge& il, GakuLogService* log) {
        if (!detachAssetsOnExit) return;
        const auto count = ReleaseBundleContainers(il, false);
        if (count && log && log->write) {
            const auto message = "[GakuStage] Released photography bundle containers before scene unload: " +
                std::to_string(count);
            log->write(log->context, GAKU_LOG_INFO, message.c_str());
        }
    }

    int32_t Tick(UnityIl2CppBridge& il, GakuLogService* log = nullptr,
                 bool (*prepareScene)(UnityIl2CppBridge&, int, void*) = nullptr, void* prepareContext = nullptr,
                 const RepairCache& repair = {}) {
        auto report = [log](GakuLogLevel level, const char* message) {
            if (log && log->write) log->write(log->context, level, message);
        };
        DetachForPhotographyExit(il, log);
        if (opHandle) {
            void* request = il.gcTarget(opHandle);
            if (!il.ReadBool(il.mIsDone, request)) return 2;
            if (step == Step::OpeningBundle) {
                void* bundle = il.Invoke(il.mGetAssetBundle, request);
                void* handle = bundle ? il.gcNew(bundle, false) : nullptr;
                if (openingTimelineMemory) {
                    openingTimelineMemory = false;
                    FreeHandle(il,cachedMemoryHandle);
                    report(handle ? GAKU_LOG_INFO : GAKU_LOG_WARNING,
                        ((handle ? "[GakuStage] Timeline loaded from memory: " :
                                   "[GakuStage] Timeline memory load failed: ") + dependencies.back()).c_str());
                }
                if (openingCachedBundle) {
                    openingCachedBundle = false;
                    const bool wasMasked = cachedMemoryHandle != nullptr;
                    FreeHandle(il, cachedMemoryHandle);
                    const auto& original = dependencies[nextDependency - 1];
                    if (handle) {
                        report(GAKU_LOG_INFO, ((wasMasked ? "[GakuStage] Loaded masked Octo bundle in memory for " :
                            "[GakuStage] Loaded UnityFS from Octo cache for ") + original).c_str());
                    } else if (!wantUnmount && pendingBundlePath.empty()) {
                        FreeHandle(il, opHandle);
                        report(GAKU_LOG_WARNING, ("[GakuStage] Octo load failed, trying prepared bundle: " + original).c_str());
                        if (OpenFile(il, original)) return 2;
                    }
                }
                if (openingDependency && handle) dependencyHandles.push_back(handle);
                if (!openingDependency) bundleHandle = handle;
                FreeHandle(il, opHandle);
                DetachForPhotographyExit(il, log);
                if (openingDependency && !wantUnmount && pendingBundlePath.empty()) {
                    if (handle && OpenNextBundle(il)) return 2;
                    report(GAKU_LOG_WARNING, ("[GakuStage] Dependency load failed near " +
                        dependencies[nextDependency - 1]).c_str());
                    step = Step::Failed;
                }
            }
            FreeHandle(il, opHandle);
        }

        VenueHost host{*this, il};
        bool roomChecked = false;
        if (venue.phase == StageVenueSession::Phase::Removing) {
            roomChecked = true;
            step = Step::OpeningBundle;
            if (!venue.Removed(host)) step = Step::Failed;
            else if (venue.OwnsTransition()) report(GAKU_LOG_INFO, "[GakuStage] Photography room retired before Live load.");
        }
        const bool replacing = wantUnmount || !pendingBundlePath.empty();
        if (step == Step::CheckingCache) {
            if (cacheScan.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return 2;
            try {
                auto scan = cacheScan.get();
                if (!replacing) {
                    if (repairAttempted) {
                        // Keep already verified dependencies from this mount.
                        cachedBundles.merge(scan.found);
                    } else {
                        cachedBundles = std::move(scan.found);
                    }
                    if (!cachedBundles.empty())
                        report(GAKU_LOG_INFO, ("[GakuStage] Independently verified Octo bundles=" +
                            std::to_string(cachedBundles.size())).c_str());
                    if (scan.missing.empty() && OpenNextBundle(il)) {
                        step = Step::OpeningBundle;
                        report(GAKU_LOG_INFO, ("[GakuStage] Opening " + dependencies.back()).c_str());
                        return 2;
                    }
                    if (!scan.missing.empty() && repair && !repairAttempted) {
                        repairEntries = std::move(scan.missing);
                        step = Step::Downloading;
                        repairStartDeadline = GetTickCount64() + 30000;
                        return 2;
                    }
                    report(GAKU_LOG_WARNING, "[GakuStage] Verified stage resources could not be opened or remain missing.");
                    step = Step::Failed;
                } else {
                    step = Step::Idle;
                }
            } catch (...) {
                report(GAKU_LOG_WARNING, "[GakuStage] Could not verify Octo cache dependencies.");
                step = Step::Failed;
            }
        }
        if (step == Step::LoadingScene) {
            mountedSceneHandle = FindScene(il, sceneName);
            if (mountedSceneHandle) {
                const int count = IsolateStageInput(il, mountedSceneHandle);
                const auto message = std::string("[GakuStage] Input isolation scene=") +
                    std::to_string(mountedSceneHandle) + (count < 0 ? " incomplete" :
                    " disabled=" + std::to_string(count));
                report(count < 0 ? GAKU_LOG_WARNING : GAKU_LOG_INFO, message.c_str());
            }
            if (!replacing && mountedSceneHandle &&
                (!prepareScene || prepareScene(il, mountedSceneHandle, prepareContext)) &&
                (!replaceBackground || (venue.OwnsTransition()
                    ? (venue.Commit(host, mountedSceneHandle) &&
                       PrepareCamera(il, il.Invoke(il.mCameraMain, nullptr), 0))
                    : HidePhotoBackground(il, log)))) {
                report(GAKU_LOG_INFO, "[GakuStage] Stage scene and enabled renderers verified.");
                step = Step::Active;
                return 1;
            }
            step = replacing ? Step::Idle : Step::Failed;
            if (!replacing) report(GAKU_LOG_WARNING, "[GakuStage] Loaded scene name or enabled stage/background renderers could not be verified.");
        }
        if (step == Step::UnloadingScene) {
            if (mountedSceneHandle && !ContainsScene(il, mountedSceneHandle)) mountedSceneHandle = 0;
            step = failAfterUnload ? Step::Failed : Step::Idle;
        }
        if (replacing || step == Step::Failed || step == Step::RestoringRoom) {
            if (pendingBundlePath.empty()) timelineMemory.reset();
            RestorePhotoBackground(il, log);
            if (mountedSceneHandle && !ContainsScene(il, mountedSceneHandle)) {
                mountedSceneHandle = 0;
                unloadBlocked = false;
                report(GAKU_LOG_INFO, "[GakuStage] Mounted scene was already removed by Unity.");
            }
            if (mountedSceneHandle) {
                if (venue.OwnsTransition() && venue.SameOwner(host.Owner()) && host.Active() == mountedSceneHandle &&
                    !host.Activate(venue.owner)) {
                    report(GAKU_LOG_WARNING, "[GakuStage] Could not reactivate Photography before venue unload.");
                    return -1;
                }
                if (unloadBlocked && !replacing) return -1;
                void* args[]{&mountedSceneHandle};
                void* operation = il.Invoke(il.mUnloadSceneAsync, nullptr, args);
                if (!operation) {
                    report(GAKU_LOG_WARNING, "[GakuStage] Could not start stage scene unload.");
                    unloadBlocked = true;
                    pendingBundlePath.clear();
                    wantUnmount = false;
                    step = Step::Failed;
                    return -1;
                }
                unloadBlocked = false;
                opHandle = il.gcNew(operation, false);
                failAfterUnload = !replacing;
                step = Step::UnloadingScene;
                return 2;
            }
            const bool restoringRoom = venue.OwnsTransition();
            if (restoringRoom) {
                const auto previousPhase = venue.phase;
                switch (venue.Restore(host)) {
                case StageVenueSession::Result::Wait:
                    step = Step::RestoringRoom;
                    return 2;
                case StageVenueSession::Result::Failed:
                    if (previousPhase != StageVenueSession::Phase::Broken)
                        report(GAKU_LOG_WARNING, "[GakuStage] Photography room restoration failed.");
                    step = Step::Failed;
                    pendingBundlePath.clear();
                    wantUnmount = false;
                    ReleaseBundle(il, log);
                    return -1;
                case StageVenueSession::Result::Done:
                    expectedBackground = host.Room();
                    report(GAKU_LOG_INFO, "[GakuStage] Venue session ended.");
                    break;
                }
            }
            ReleaseBundle(il, log);
            if (replacing) step = Step::Idle;
            else if (step == Step::RestoringRoom) step = Step::Failed;
            wantUnmount = false;
            if (restoringRoom && !pendingBundlePath.empty()) return 2;
        }

        if (step == Step::Downloading) {
            const int progress = repair ? repair(!repairStarted) : -1;
            if (progress >= 0) {
                repairStarted = true;
                repairPercent = progress;
                if (progress < 100) return 2;
                repairAttempted = true;
                if (BeginOctoScan(il)) return 2;
            } else if (progress == -2 && GetTickCount64() < repairStartDeadline) {
                return 2; // A previous repair for this runner is still retiring.
            }
            report(GAKU_LOG_WARNING, "[GakuStage] Could not repair the missing Octo stage dependencies.");
            ReleaseBundle(il, log);
            step = Step::Failed;
            return -1;
        }

        if (step == Step::Idle && !pendingBundlePath.empty()) {
            auto path = std::move(pendingBundlePath);
            pendingBundlePath.clear();
            auto bundlePath = std::filesystem::path(std::u8string(path.begin(), path.end()));
            auto manifestPath = bundlePath;
            manifestPath += L".deps";
            std::string manifestText;
            if (!stageResources.Read(manifestPath,manifestText) && stageResources.Has(manifestPath)) {
                report(GAKU_LOG_WARNING, "[GakuStage] Invalid packed dependency list.");
                step=Step::Failed;
                return -1;
            }
            std::istringstream manifest(std::move(manifestText));
            for (std::string name; std::getline(manifest, name);) {
                if (!name.empty() && name.back() == '\r') name.pop_back();
                if (name.empty()) continue;
                const auto file = std::filesystem::path(std::u8string(name.begin(), name.end()));
                if (file != file.filename() || file.extension() != L".bundle") {
                    step = Step::Failed;
                    report(GAKU_LOG_WARNING, "[GakuStage] Invalid dependency filename.");
                    return -1;
                }
                const auto utf8 = (bundlePath.parent_path() / file).u8string();
                dependencies.emplace_back(utf8.begin(), utf8.end());
            }
            dependencies.push_back(path);
            if (pendingOctoCache) {
                if (BeginOctoScan(il)) return 2;
                step = Step::Failed;
                report(GAKU_LOG_WARNING, "[GakuStage] Could not start Octo cache verification.");
                return -1;
            }
            if (OpenNextBundle(il)) {
                step = Step::OpeningBundle;
                report(GAKU_LOG_INFO, ("[GakuStage] Opening " + path).c_str());
                return 2;
            }
            step = Step::Failed;
            report(GAKU_LOG_WARNING, "[GakuStage] AssetBundle.LoadFromFileAsync could not start.");
        }
        if (step == Step::OpeningBundle) {
            void* bundle = bundleHandle ? il.gcTarget(bundleHandle) : nullptr;
            void* paths = bundle ? il.Invoke(il.mGetAllScenePaths, bundle) : nullptr;
            const auto sceneCount = paths ? il.arrayLength(paths) : 0;
            if (sceneCount == 1) {
                void* path = reinterpret_cast<void**>(static_cast<char*>(paths) + 32)[0];
                sceneName = std::filesystem::path(ReadString(path)).stem().wstring();
                if (!sceneName.empty() && !FindScene(il, sceneName)) {
                    if (allowVenueSwap && replaceBackground && !roomChecked &&
                        venue.Begin(host, sceneName, photographyOwner, expectedBackground)) {
                        // Leave OpeningBundle before awaiting this different type of operation.
                        step = Step::RemovingRoom;
                        return 2;
                    }
                    int32_t additive = 1;
                    void* args[]{path, &additive};
                    if (void* operation = il.Invoke(il.mLoadSceneAsync, nullptr, args)) {
                        opHandle = il.gcNew(operation, false);
                        step = Step::LoadingScene;
                        return 2;
                    }
                }
            }
            if (venue.OwnsTransition()) { step = Step::Failed; return 2; }
            ReleaseBundle(il, log);
            step = Step::Failed;
            if (!bundle) report(GAKU_LOG_WARNING, "[GakuStage] Unity could not open the selected bundle.");
            else if (sceneCount == 0) report(GAKU_LOG_WARNING, "[GakuStage] Bundle contains no streamed Unity scene.");
            else report(GAKU_LOG_WARNING, "[GakuStage] Bundle must contain one loadable scene with an unused name.");
        }
        if (step == Step::Active && visibilitySampleTicks > 0 && --visibilitySampleTicks == 0 &&
            il.mRendererIsVisible && log && log->write) {
            size_t visible = 0;
            for (void* handle : stageRendererHandles) {
                void* renderer = il.gcTarget(handle);
                if (renderer && il.ReadBool(il.mRendererIsVisible, renderer)) ++visible;
            }
            const auto message = "[GakuStage] Unity renderer visibility after mount: " +
                std::to_string(visible) + "/" + std::to_string(stageRendererHandles.size());
            log->write(log->context, visible ? GAKU_LOG_INFO : GAKU_LOG_WARNING, message.c_str());
        }
        if (step == Step::Failed) return -1;
        return step == Step::Active ? 1 : 0;
    }

    bool failAfterUnload = false;
    bool unloadBlocked = false;
};

}  // namespace GakuStage
