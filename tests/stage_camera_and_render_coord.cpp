// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstring>
#include <iostream>
#include <unordered_set>
#include "GakuStagePlugin.cpp"

namespace {

int renderManagerClass;
int beginCameraRenderingMethod;
void* beginCameraRenderingAddr = reinterpret_cast<void*>(&beginCameraRenderingMethod);
void* beginCameraMethodObj = reinterpret_cast<void*>(&beginCameraRenderingAddr);
void* dummyAssemblies[]{&renderManagerClass};

int coordRegisterCalls = 0;
int coordUnregisterCalls = 0;
int hookAcquireCalls = 0;
int hookReleaseCalls = 0;
bool coordServiceAvailable = true;
uint32_t coordCapabilities = GAKU_RENDER_COORD_CAP_CAMERA_EVENTS;
GakuRenderCoordinationCallbacksV1 savedCoordCallbacks{};

struct DummyCamera { int id; };
DummyCamera dummyCam{42};
DummyCamera dummyPhotoCam{7};

GakuStatus GAKU_CALL MockCoordRegister(void*, const GakuRenderCoordinationCallbacksV1* cb) {
    ++coordRegisterCalls;
    savedCoordCallbacks = *cb;
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockCoordUnregister(void*) {
    ++coordUnregisterCalls;
    savedCoordCallbacks = {};
    return GAKU_OK;
}
uint32_t GAKU_CALL MockCoordCapabilities(void*) {
    return coordCapabilities;
}

GakuStatus GAKU_CALL MockHookAcquire(void*, void* target, void* detour, void** original) {
    ++hookAcquireCalls;
    assert(target == beginCameraRenderingAddr && detour && original);
    *original = nullptr;
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockHookRelease(void*, void* target) {
    ++hookReleaseCalls;
    assert(target == beginCameraRenderingAddr);
    return GAKU_OK;
}

GakuCameraProviderCallbacksV1 stageProviderCb{};
bool providerRegistered = false;
bool rejectProvider = false;
bool cameraAuthServiceAvailable = true;
uint64_t nextLeaseId = 10;
uint64_t activeLeaseId = 0;
std::string activeLeaseOwner;
void* activeLeaseCam = nullptr;
bool cameraReady = true;
bool actorsOwned = false;
int releaseCalls = 0;
int handoffConfirmCalls = 0;

GakuStatus GAKU_CALL MockCamRegister(void*, const GakuCameraProviderCallbacksV1* cb) {
    if (rejectProvider) return GAKU_E_SIZE;
    providerRegistered = true;
    stageProviderCb = *cb;
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockCamUnregister(void*) {
    providerRegistered = false;
    stageProviderCb = {};
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockCamAcquire(void* ctx, void* cam, uint32_t, uint32_t flags,
                                    uint64_t* outId, uint32_t* outState, uint64_t* outEpoch) {
    const std::string requester = ctx ? static_cast<const char*>(ctx) : "unknown";
    if (activeLeaseId) {
        if (activeLeaseOwner != requester) {
            if (!(flags & GAKU_CAMERA_ACQUIRE_REQUEST_HANDOFF)) return GAKU_E_CONFLICT;
            if (activeLeaseOwner == "gakustage" && stageProviderCb.onReleaseRequested) {
                const uint64_t prevId = activeLeaseId;
                stageProviderCb.onReleaseRequested(stageProviderCb.userData, prevId, GAKU_CAMERA_RELEASE_HANDOFF);
            } else {
                activeLeaseId = 0;
                activeLeaseOwner.clear();
            }
        }
    }
    activeLeaseId = ++nextLeaseId;
    activeLeaseOwner = requester;
    activeLeaseCam = cam;
    *outId = activeLeaseId;
    *outState = GAKU_CAMERA_LEASE_ACTIVE;
    if (outEpoch) *outEpoch = activeLeaseId;
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockCamGetState(void*, uint64_t id, uint32_t* outState, uint64_t* outEpoch) {
    *outState = (activeLeaseId == id) ? GAKU_CAMERA_LEASE_ACTIVE : GAKU_CAMERA_LEASE_REVOKED;
    if (outEpoch) *outEpoch = activeLeaseId;
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockCamConfirmRelease(void*, uint64_t id, GakuStatus status) {
    assert(status == GAKU_OK && activeLeaseId == id);
    ++handoffConfirmCalls;
    activeLeaseId = 0;
    activeLeaseOwner.clear();
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockCamRelease(void*, uint64_t id, uint32_t) {
    if (activeLeaseId == id) {
        ++releaseCalls;
        activeLeaseId = 0;
        activeLeaseOwner.clear();
        activeLeaseCam = nullptr;
    }
    return GAKU_OK;
}
GakuStatus GAKU_CALL MockCamSnapshot(void*, uint32_t size, GakuCameraAuthoritySnapshotV1* snap) {
    assert(size >= sizeof(GakuCameraAuthoritySnapshotV1));
    *snap = {1, sizeof(*snap)};
    if (actorsOwned) strcpy_s(snap->activeOwnerId, "gakuactors");
    else if (!activeLeaseOwner.empty()) strcpy_s(snap->activeOwnerId, activeLeaseOwner.c_str());
    return GAKU_OK;
}

bool motionHas = true;
bool motionPlaying = false;
bool motionTrackCamera = true;
float motionPlaybackSeconds = 0.0f;
int32_t motionOwnerScene = 17;
bool motionPhotoOnly = false;
bool poseServiceAvailable = true;
uint32_t posePlaybackState = GAKU_STAGE_MOTION_STOPPED;
uint8_t poseOwnsActorPose = 0;
uint8_t poseHasMotion = 1;
uint8_t poseTrackCamera = 0;
int32_t poseOwnerScene = 0;
uint32_t poseAbiVersion = kGakuStageMotionPoseVersion;
uint32_t poseStructSize = sizeof(GakuStageMotionPose);
int readPoseCount = 0;
uint32_t motionHandoffReleased = 0;
int motionHandoffRequests = 0;

bool ReadMotionState(GakuStageMotionInput* output) {
    *output = {};
    output->photography = !motionPhotoOnly;
    output->ownerScene = motionPhotoOnly ? 0 : motionOwnerScene;
    output->backgroundScene = motionPhotoOnly ? 0 : 19;
    output->hasMotion = motionHas;
    output->playing = motionPlaying;
    output->trackCamera = motionTrackCamera;
    output->playbackSeconds = motionPlaybackSeconds;
    return true;
}

bool ReadMotionPoseState(GakuStageMotionPose* output) {
    *output = {};
    ++readPoseCount;
    output->abiVersion = poseAbiVersion;
    output->structSize = poseStructSize;
    output->playbackState = posePlaybackState;
    output->drivingActorCount = poseOwnsActorPose ? 1u : 0u;
    output->ownsActorPose = poseOwnsActorPose;
    output->hasMotion = poseHasMotion;
    output->trackCamera = poseTrackCamera;
    output->ownerScene = poseOwnerScene;
    if (poseOwnsActorPose) output->drivingActors[0] = &dummyPhotoCam;
    return true;
}

GakuStatus GAKU_CALL MockHostQuery(void* hostCtx, const char* name, uint32_t version, uint32_t size, void* out) {
    const std::string_view svc(name);
    if (svc == GAKU_SERVICE_RENDER_COORDINATION) {
        if (!coordServiceAvailable) return GAKU_E_UNAVAILABLE;
        assert(version == GAKU_RENDER_COORDINATION_VERSION && size >= sizeof(GakuRenderCoordinationServiceV1));
        GakuRenderCoordinationServiceV1 table{};
        table.abiVersion = GAKU_RENDER_COORDINATION_VERSION;
        table.structSize = sizeof(table);
        table.context = hostCtx;
        table.getCapabilities = MockCoordCapabilities;
        table.registerObserver = MockCoordRegister;
        table.unregisterObserver = MockCoordUnregister;
        std::memcpy(out, &table, sizeof(table));
        return GAKU_OK;
    }
    if (svc == GAKU_SERVICE_HOOKS) {
        GakuHookService hooks{1, sizeof(hooks), hostCtx, MockHookAcquire, MockHookRelease};
        std::memcpy(out, &hooks, sizeof(hooks));
        return GAKU_OK;
    }
    if (svc == GAKU_SERVICE_CAMERA) {
        GakuCameraServiceV1 cam{};
        cam.abiVersion = 1;
        cam.structSize = sizeof(cam);
        cam.isReady = [](void*) -> uint32_t { return cameraReady ? 1u : 0u; };
        cam.getMainCamera = [](void*, void** outCam) -> GakuStatus {
            *outCam = &dummyPhotoCam;
            return GAKU_OK;
        };
        cam.readState = [](void*, void*, uint32_t, GakuCameraStateV1* s) -> GakuStatus {
            s->rotation[3] = 1.f;
            s->fov = 45.f;
            return GAKU_OK;
        };
        std::memcpy(out, &cam, sizeof(cam));
        return GAKU_OK;
    }
    if (svc == GAKU_SERVICE_CAMERA_AUTHORITY) {
        if (!cameraAuthServiceAvailable) return GAKU_E_UNAVAILABLE;
        GakuCameraAuthorityServiceV1 auth{};
        auth.abiVersion = 1;
        auth.structSize = sizeof(auth);
        auth.context = hostCtx;
        auth.registerProvider = MockCamRegister;
        auth.unregisterProvider = MockCamUnregister;
        auth.acquireLease = MockCamAcquire;
        auth.getLeaseState = MockCamGetState;
        auth.confirmRelease = MockCamConfirmRelease;
        auth.releaseLease = MockCamRelease;
        auth.submitState = [](void*, uint64_t, const GakuCameraDesiredStateV1*) -> GakuStatus { return GAKU_OK; };
        auth.getSnapshot = MockCamSnapshot;
        std::memcpy(out, &auth, sizeof(auth));
        return GAKU_OK;
    }
    if (svc == kGakuStageMotionInputService) {
        GakuStageMotionInputV1 m{version, size, ReadMotionState};
        std::memcpy(out, &m, sizeof(m));
        return GAKU_OK;
    }
    if (svc == kGakuStageMotionPoseService) {
        if (!poseServiceAvailable) return GAKU_E_UNAVAILABLE;
        GakuStageMotionPoseV1 p{version, size, ReadMotionPoseState};
        std::memcpy(out, &p, sizeof(p));
        return GAKU_OK;
    }
    if (svc == "gakumotion.camera-handoff") {
        GakuStage::StageRuntimeState::MotionCameraHandoff h{};
        h.abiVersion = 1;
        h.structSize = sizeof(h);
        h.request = [](uint32_t on) -> uint32_t {
            if (on) ++motionHandoffRequests;
            return 1u;
        };
        h.isReleased = []() -> uint32_t { return motionHandoffReleased; };
        std::memcpy(out, &h, sizeof(h));
        return GAKU_OK;
    }
    return GAKU_E_UNAVAILABLE;
}

int sceneHandles[]{17, 19};
int activeScene = 17;
int sceneCount = 2;
int sceneManagerObj;
int activeMethod, countMethod, atMethod, nameMethod;
struct MockStr { char p[16]{}; int32_t len{}; wchar_t s[24]{}; };
MockStr strPhoto{{}, 11, L"Photography"}, strEnv{{}, 15, L"env_3d_testroom"};

void* MockIlFindClass(void*, const char* ns, const char* name) {
    if (std::string_view(ns) == "UnityEngine.Rendering" && std::string_view(name) == "RenderPipelineManager")
        return &renderManagerClass;
    if (std::string_view(ns) == "UnityEngine.SceneManagement" && std::string_view(name) == "SceneManager")
        return &sceneManagerObj;
    return nullptr;
}

namespace external_cam_mock {
int cGameObject, cCamera, cObject, cUrpData, cBrain, cCanvas, cTransform, cComponent;
int mGoCtor, mGoAddComp, mGoGetComp, mGoSetTag, mGoSetActive, mGoGetTransform;
int mCamCopy, mCamResetProj, mCamResetView, mCamGetTarget, mCamSetTarget, mCamGetEnabled, mCamSetEnabled;
int mCamGetFov, mCamSetFov, mCamGetSize, mCamSetSize, mCamGetOrtho, mCamSetOrtho, mCamMain;
int mObjDestroy, mObjAlive, mObjFindAll;
int mUrpStack, mUrpGetMask, mUrpSetMask;
int mBrainSetEnabled;
int mCanvasGetCam, mCanvasSetCam, mCanvasGetMode;
int mTrGetPos, mTrSetPos, mTrGetRot, mTrSetRot;
int mCompGetGo;
int fRendererIdx, fVolumeMask;

struct MethodEntry {
    void* klass;
    const char* name;
    uint32_t argc;
    const char* p0;
    const char* p1;
    void* handle;
};
const MethodEntry kMethods[]{
    {&cGameObject, ".ctor", 1, "String", nullptr, &mGoCtor},
    {&cGameObject, "AddComponent", 1, "System.Type", nullptr, &mGoAddComp},
    {&cGameObject, "GetComponent", 1, "System.Type", nullptr, &mGoGetComp},
    {&cGameObject, "set_tag", 1, "String", nullptr, &mGoSetTag},
    {&cGameObject, "SetActive", 1, "Boolean", nullptr, &mGoSetActive},
    {&cGameObject, "get_transform", 0, nullptr, nullptr, &mGoGetTransform},
    {&cCamera, "CopyFrom", 1, "Camera", nullptr, &mCamCopy},
    {&cCamera, "ResetProjectionMatrix", 0, nullptr, nullptr, &mCamResetProj},
    {&cCamera, "ResetWorldToCameraMatrix", 0, nullptr, nullptr, &mCamResetView},
    {&cCamera, "get_targetTexture", 0, nullptr, nullptr, &mCamGetTarget},
    {&cCamera, "set_targetTexture", 1, "RenderTexture", nullptr, &mCamSetTarget},
    {&cCamera, "get_enabled", 0, nullptr, nullptr, &mCamGetEnabled},
    {&cCamera, "set_enabled", 1, "Boolean", nullptr, &mCamSetEnabled},
    {&cCamera, "get_fieldOfView", 0, nullptr, nullptr, &mCamGetFov},
    {&cCamera, "set_fieldOfView", 1, "Single", nullptr, &mCamSetFov},
    {&cCamera, "get_orthographicSize", 0, nullptr, nullptr, &mCamGetSize},
    {&cCamera, "set_orthographicSize", 1, "Single", nullptr, &mCamSetSize},
    {&cCamera, "get_orthographic", 0, nullptr, nullptr, &mCamGetOrtho},
    {&cCamera, "set_orthographic", 1, "Boolean", nullptr, &mCamSetOrtho},
    {&cObject, "Destroy", 1, "UnityEngine.Object", nullptr, &mObjDestroy},
    {&cObject, "op_Implicit", 1, "UnityEngine.Object", nullptr, &mObjAlive},
    {&cObject, "FindObjectsOfType", 2, "Type", "Boolean", &mObjFindAll},
    {&cUrpData, "get_cameraStack", 0, nullptr, nullptr, &mUrpStack},
    {&cUrpData, "get_volumeLayerMask", 0, nullptr, nullptr, &mUrpGetMask},
    {&cUrpData, "set_volumeLayerMask", 1, "LayerMask", nullptr, &mUrpSetMask},
    {&cBrain, "set_enabled", 1, "Boolean", nullptr, &mBrainSetEnabled},
    {&cCanvas, "get_worldCamera", 0, nullptr, nullptr, &mCanvasGetCam},
    {&cCanvas, "set_worldCamera", 1, "Camera", nullptr, &mCanvasSetCam},
    {&cCanvas, "get_renderMode", 0, nullptr, nullptr, &mCanvasGetMode},
    {&cTransform, "get_position", 0, nullptr, nullptr, &mTrGetPos},
    {&cTransform, "set_position", 1, "Vector3", nullptr, &mTrSetPos},
    {&cTransform, "get_rotation", 0, nullptr, nullptr, &mTrGetRot},
    {&cTransform, "set_rotation", 1, "Quaternion", nullptr, &mTrSetRot},
    {&cComponent, "get_gameObject", 0, nullptr, nullptr, &mCompGetGo},
};

struct MockCanvasArray {
    char header[32]{};
    void* items[1]{};
};

int sourceGo, sourceCam, sourceUrp, sourceBrain, sourceTex, newTex;
int outputGo, outputCam, outputUrp, outputBrain, outputTransform;
int photoCanvas;
MockCanvasArray canvasArray{};
struct GcSlot { void* target; };
std::unordered_set<GcSlot*> liveHandles;

bool sourceCamEnabled = true;
bool sourceBrainEnabled = true;
bool outputGoActive = false;
bool outputCamEnabled = false;
bool outputBrainEnabled = true;
bool outputGoAlive = false;
bool outputGoDestroyed = false;
void* canvasWorldCam = &sourceCam;
void* sourceTargetTex = &sourceTex;
void* outputTargetTex = nullptr;
bool failGetTransform = false;
void* failGcNewTarget = nullptr;
bool failSyncTargets = false;
bool retBool = false;
int retInt = 0;
uint32_t retU32 = 0;
float retFloat = 0.f;
GakuStage::external::Vector3 retVec{};
GakuStage::external::Quaternion retQuat{0.f, 0.f, 0.f, 1.f};

void ResetState() {
    for (auto* h : liveHandles) delete h;
    liveHandles.clear();
    sourceCamEnabled = true;
    sourceBrainEnabled = true;
    outputGoActive = false;
    outputCamEnabled = false;
    outputBrainEnabled = true;
    outputGoAlive = false;
    outputGoDestroyed = false;
    canvasWorldCam = &sourceCam;
    sourceTargetTex = &sourceTex;
    outputTargetTex = nullptr;
    failGetTransform = false;
    failGcNewTarget = nullptr;
    failSyncTargets = false;
    canvasArray.items[0] = &photoCanvas;
}

const MethodEntry* FindEntry(void* m) {
    for (const auto& e : kMethods) if (e.handle == m) return &e;
    return nullptr;
}

void* FindClass(void*, const char* ns, const char* name) {
    const std::string_view nsv(ns ? ns : "");
    const std::string_view nm(name ? name : "");
    if (nsv == "UnityEngine" && nm == "GameObject") return &cGameObject;
    if (nsv == "UnityEngine" && nm == "Camera") return &cCamera;
    if (nsv == "UnityEngine" && nm == "Object") return &cObject;
    if (nsv == "UnityEngine.Rendering.Universal" && nm == "UniversalAdditionalCameraData") return &cUrpData;
    if (nsv == "Cinemachine" && nm == "CinemachineBrain") return &cBrain;
    if (nsv == "UnityEngine" && nm == "Canvas") return &cCanvas;
    if (nsv == "UnityEngine" && nm == "Transform") return &cTransform;
    if (nsv == "UnityEngine" && nm == "Component") return &cComponent;
    return nullptr;
}

void* ClassGetMethod(void* klass, const char* name, int args) {
    for (const auto& e : kMethods) {
        if (e.klass == klass && std::strcmp(e.name, name) == 0 && static_cast<int>(e.argc) == args)
            return e.handle;
    }
    return nullptr;
}

void* ClassGetMethods(void* klass, void** iter) {
    size_t idx = reinterpret_cast<size_t>(*iter);
    while (idx < std::size(kMethods)) {
        if (kMethods[idx].klass == klass) {
            *iter = reinterpret_cast<void*>(idx + 1);
            return kMethods[idx].handle;
        }
        ++idx;
    }
    return nullptr;
}

void* Invoke(void* m, void* obj, void** params, void** exc) {
    if (exc) *exc = nullptr;
    if (m == &mCamMain) return &sourceCam;
    if (m == &mCompGetGo) {
        if (obj == &sourceCam) return &sourceGo;
        if (obj == &outputCam) return &outputGo;
        return nullptr;
    }
    if (m == &mGoCtor) {
        if (obj == &outputGo) outputGoAlive = true;
        return nullptr;
    }
    if (m == &mGoAddComp) {
        void* ty = params ? params[0] : nullptr;
        if (ty == &cCamera) return &outputCam;
        if (ty == &cUrpData) return &outputUrp;
        if (ty == &cBrain) return &outputBrain;
        return nullptr;
    }
    if (m == &mGoGetComp) {
        void* ty = params ? params[0] : nullptr;
        if (obj == &sourceGo && ty == &cUrpData) return &sourceUrp;
        if (obj == &sourceGo && ty == &cBrain) return &sourceBrain;
        return nullptr;
    }
    if (m == &mGoSetActive) {
        if (obj == &outputGo && params) outputGoActive = *static_cast<bool*>(params[0]);
        return nullptr;
    }
    if (m == &mGoGetTransform) {
        if (obj == &outputGo && !failGetTransform) return &outputTransform;
        return nullptr;
    }
    if (m == &mCamGetEnabled) {
        if (obj == &sourceCam) retBool = sourceCamEnabled;
        else if (obj == &outputCam) retBool = outputCamEnabled;
        else if (obj == &sourceBrain) retBool = sourceBrainEnabled;
        else if (obj == &outputBrain) retBool = outputBrainEnabled;
        else retBool = false;
        return &retBool;
    }
    if (m == &mCamSetEnabled) {
        const bool v = params && *static_cast<bool*>(params[0]);
        if (obj == &sourceCam) sourceCamEnabled = v;
        else if (obj == &outputCam) outputCamEnabled = v;
        else if (obj == &sourceBrain) sourceBrainEnabled = v;
        else if (obj == &outputBrain) outputBrainEnabled = v;
        return nullptr;
    }
    if (m == &mBrainSetEnabled) {
        const bool v = params && *static_cast<bool*>(params[0]);
        if (obj == &sourceBrain) sourceBrainEnabled = v;
        else if (obj == &outputBrain) outputBrainEnabled = v;
        return nullptr;
    }
    if (m == &mCamGetTarget) {
        if (obj == &sourceCam) return failSyncTargets ? &newTex : sourceTargetTex;
        if (obj == &outputCam) return outputTargetTex;
        return nullptr;
    }
    if (m == &mCamSetTarget) {
        if (failSyncTargets) {
            if (exc) *exc = reinterpret_cast<void*>(1);
            return nullptr;
        }
        if (obj == &outputCam && params) outputTargetTex = params[0];
        return nullptr;
    }
    if (m == &mCamGetFov) { retFloat = 45.f; return &retFloat; }
    if (m == &mCamGetSize) { retFloat = 2.f; return &retFloat; }
    if (m == &mCamGetOrtho) { retBool = false; return &retBool; }
    if (m == &mTrGetPos) { retVec = {}; return &retVec; }
    if (m == &mTrGetRot) { retQuat = {0.f, 0.f, 0.f, 1.f}; return &retQuat; }
    if (m == &mObjAlive) {
        void* target = params ? params[0] : nullptr;
        if (target == &outputGo || target == &outputCam || target == &outputTransform)
            retBool = outputGoAlive && !outputGoDestroyed;
        else
            retBool = (target != nullptr);
        return &retBool;
    }
    if (m == &mObjDestroy) {
        if (params && params[0] == &outputGo) {
            outputGoAlive = false;
            outputGoDestroyed = true;
        }
        return nullptr;
    }
    if (m == &mObjFindAll) return &canvasArray;
    if (m == &mCanvasGetMode) { retInt = 1; return &retInt; }
    if (m == &mCanvasGetCam) return canvasWorldCam;
    if (m == &mCanvasSetCam) {
        if (obj == &photoCanvas && params) canvasWorldCam = params[0];
        return nullptr;
    }
    if (m == &mUrpGetMask) { retU32 = 0xffu; return &retU32; }
    return nullptr;
}

void InitBridge(GakuStage::UnityIl2CppBridge& il) {
    il.ready = il.initialized = true;
    il.domainGet = []() -> void* { return &cGameObject; };
    il.domainGetAssemblies = [](void*, size_t* n) -> void** { *n = 1; return dummyAssemblies; };
    il.assemblyGetImage = [](void* p) -> void* { return p; };
    il.classFromName = FindClass;
    il.classGetMethod = ClassGetMethod;
    il.classGetMethods = ClassGetMethods;
    il.methodGetName = [](void* m) -> const char* {
        const auto* e = FindEntry(m);
        return e ? e->name : "";
    };
    il.methodGetParamCount = [](void* m) -> uint32_t {
        const auto* e = FindEntry(m);
        return e ? e->argc : 0u;
    };
    il.methodGetParam = [](void* m, uint32_t i) -> void* {
        const auto* e = FindEntry(m);
        if (!e) return nullptr;
        return const_cast<char*>(i == 0 ? e->p0 : e->p1);
    };
    il.typeGetName = [](void* p) -> char* { return static_cast<char*>(p); };
    il.classGetType = [](void* k) -> void* { return k; };
    il.typeGetObject = [](void* t) -> void* { return t; };
    il.runtimeInvoke = Invoke;
    il.objectUnbox = [](void* p) { return p; };
    il.stringNew = [](const char* s) -> void* { return const_cast<char*>(s); };
    il.arrayLength = [](void* arr) -> uintptr_t { return arr == &canvasArray ? 1u : 0u; };
    il.gcNew = [](void* obj, bool) -> void* {
        if (!obj || obj == failGcNewTarget) return nullptr;
        auto* slot = new GcSlot{obj};
        liveHandles.insert(slot);
        return slot;
    };
    il.gcTarget = [](void* h) -> void* {
        auto* slot = static_cast<GcSlot*>(h);
        return (slot && liveHandles.count(slot)) ? slot->target : nullptr;
    };
    il.gcFree = [](void* h) {
        auto* slot = static_cast<GcSlot*>(h);
        if (slot && liveHandles.erase(slot)) delete slot;
    };
    il.objectNew = [](void* klass) -> void* {
        return klass == &cGameObject ? &outputGo : nullptr;
    };
    il.classGetFieldFromName = [](void*, const char* name) -> void* {
        if (std::strcmp(name, "m_RendererIndex") == 0) return &fRendererIdx;
        if (std::strcmp(name, "m_VolumeLayerMask") == 0) return &fVolumeMask;
        return nullptr;
    };
    il.fieldGetValue = [](void*, void*, void* out) { std::memset(out, 0, 8); };
    il.fieldSetValue = [](void*, void*, void*) {};
    il.mCameraMain = &mCamMain;
    il.mComponentGetGo = &mCompGetGo;
    il.mFindObjectsOfType = &mObjFindAll;
}
} // namespace external_cam_mock

} // namespace

int main() {
    using namespace GakuStage;

    // 1. Render coordination preference and hook fallback in NativePerformance
    UnityIl2CppBridge il{};
    il.ready = il.initialized = true;
    il.domainGet = []() -> void* { return &renderManagerClass; };
    il.domainGetAssemblies = [](void*, size_t* n) -> void** { *n = 1; return dummyAssemblies; };
    il.assemblyGetImage = [](void* p) -> void* { return p; };
    il.classFromName = MockIlFindClass;
    il.classGetMethods = [](void* klass, void** iter) -> void* {
        if (klass == &renderManagerClass && !*iter) {
            *iter = reinterpret_cast<void*>(1);
            return beginCameraMethodObj;
        }
        return nullptr;
    };
    il.methodGetName = [](void* m) -> const char* {
        return m == beginCameraMethodObj ? "BeginCameraRendering" : "";
    };
    il.methodGetParamCount = [](void* m) -> uint32_t {
        return m == beginCameraMethodObj ? 2u : 0u;
    };
    il.methodGetParam = [](void*, uint32_t index) -> void* {
        static int p0, p1;
        return index == 0 ? &p0 : &p1;
    };
    il.typeGetName = [](void* param) -> char* {
        static int pIdx = 0;
        (void)param;
        return const_cast<char*>((++pIdx % 2) ? "UnityEngine.Rendering.ScriptableRenderContext" : "UnityEngine.Camera");
    };

    GakuHostApi host{1, sizeof(host), const_cast<char*>("gakustage"), MockHostQuery};
    {
        NativePerformance perf;
        coordServiceAvailable = true;
        coordCapabilities = GAKU_RENDER_COORD_CAP_CAMERA_EVENTS;
        assert(perf.ConnectCameraRender(il, host));
        assert(coordRegisterCalls == 1 && hookAcquireCalls == 0);
        assert(savedCoordCallbacks.onBeginCameraPre != nullptr);
        savedCoordCallbacks.onBeginCameraPre(savedCoordCallbacks.userData, &dummyCam, GAKU_CAMERA_ROLE_NORMAL_MAIN);
        perf.ReleaseCamera(il);
        assert(coordUnregisterCalls == 1 && hookReleaseCalls == 0);

        // Fallback to GAKU_SERVICE_HOOKS when render-coordination lacks capability or is absent.
        coordCapabilities = GAKU_RENDER_COORD_CAP_NONE;
        assert(perf.ConnectCameraRender(il, host));
        assert(coordRegisterCalls == 1 && hookAcquireCalls == 1);
        perf.ReleaseCamera(il);
        assert(hookReleaseCalls == 1);

        coordServiceAvailable = false;
        assert(perf.ConnectCameraRender(il, host));
        assert(hookAcquireCalls == 2);
        perf.ReleaseCamera(il);
        assert(hookReleaseCalls == 2);
        std::cout << "PASS RenderCoordination observer preferred with clean unregister and AcquireHook fallback.\n";
    }

    // 2. StageFreeCamera shared output lease + cooperative yield
    {
        StageFreeCamera fc;
        fc.Init(host);
        assert(providerRegistered);

        bool callbackFired = false;
        fc.SetOutputReleaseHandler([](void* ctx, uint32_t mode) {
            assert(mode == GAKU_CAMERA_RELEASE_HANDOFF);
            *static_cast<bool*>(ctx) = true;
        }, &callbackFired);

        assert(fc.AcquireOutput(&dummyPhotoCam, 100) == StageFreeCamera::OutputAcquire::Active);
        assert(activeLeaseOwner == "gakustage" && activeLeaseId != 0);

        // Motion ACQUIRE_DEFAULT must conflict while Stage output holds the lease.
        uint64_t motionId = 0;
        uint32_t motionState = 0;
        assert(MockCamAcquire(const_cast<char*>("gakumotion"), &dummyPhotoCam,
                              GAKU_CAMERA_RES_POSE, GAKU_CAMERA_ACQUIRE_DEFAULT,
                              &motionId, &motionState, nullptr) == GAKU_E_CONFLICT);

        // Handoff requester triggers cooperative output release and confirmation.
        uint64_t actorsId = 0;
        uint32_t actorsState = 0;
        assert(MockCamAcquire(const_cast<char*>("gakuactors"), &dummyPhotoCam,
                              GAKU_CAMERA_RES_POSE, GAKU_CAMERA_ACQUIRE_REQUEST_HANDOFF,
                              &actorsId, &actorsState, nullptr) == GAKU_OK);
        assert(callbackFired && handoffConfirmCalls == 1 && activeLeaseOwner == "gakuactors");
        assert(fc.outputLease == 0);

        // Re-acquiring output lease reclaims from gakuactors on request.
        assert(fc.AcquireOutput(&dummyPhotoCam, 200) == StageFreeCamera::OutputAcquire::Active);
        assert(activeLeaseOwner == "gakustage");
        fc.ReleaseOutput();
        assert(releaseCalls == 1 && activeLeaseId == 0);
        fc.Shutdown();
        assert(!providerRegistered);
        std::cout << "PASS StageOutputCamera CameraAuthority lease blocks default steal and yields cleanly on handoff.\n";
    }

    // 3. StageFreeCamera distinguishes legacy absent authority vs rejected registration
    {
        cameraAuthServiceAvailable = false;
        StageFreeCamera legacy;
        legacy.Init(host);
        assert(!legacy.authorityServicePresent);
        assert(!legacy.registered && legacy.registerStatus == GAKU_E_UNAVAILABLE);
        assert(legacy.AcquireOutput(&dummyPhotoCam, 100) == StageFreeCamera::OutputAcquire::Active);
        assert(legacy.outputLease == 0);
        cameraAuthServiceAvailable = true;

        rejectProvider = true;
        StageFreeCamera rejected;
        rejected.Init(host);
        assert(rejected.authorityServicePresent);
        assert(!rejected.registered && rejected.registerStatus == GAKU_E_SIZE);
        activeLeaseOwner = "gakumotion";
        activeLeaseId = 444;
        const auto result = rejected.AcquireOutput(&dummyPhotoCam, 100);
        assert(result == StageFreeCamera::OutputAcquire::Failed);
        assert(rejected.outputLease == 0 && activeLeaseOwner == "gakumotion");
        rejected.Shutdown();
        assert(!rejected.authorityServicePresent && rejected.registerStatus == GAKU_E_UNAVAILABLE);
        activeLeaseId = 0;
        activeLeaseOwner.clear();
        rejectProvider = false;
        std::cout << "PASS StageFreeCamera rejects output when CameraAuthority is present but registration failed.\n";
    }

    // 4. StageTick consumes gakumotion.stage-pose/v1 across all 5 states and falls back to stage-input/v1
    {
        auto& st = State();
        st.host = host;
        st.il2cpp.ready = st.il2cpp.initialized = true;
        st.il2cpp.domainGet = il.domainGet;
        st.il2cpp.domainGetAssemblies = il.domainGetAssemblies;
        st.il2cpp.assemblyGetImage = il.assemblyGetImage;
        st.il2cpp.classFromName = il.classFromName;
        st.il2cpp.classGetMethod = [](void* klass, const char* name, int args) -> void* {
            return klass == &sceneManagerObj && std::string_view(name) == "GetActiveScene" && !args
                ? &activeMethod : nullptr;
        };
        st.il2cpp.runtimeInvoke = [](void* m, void*, void** params, void**) -> void* {
            if (m == &activeMethod) return &activeScene;
            if (m == &countMethod) return &sceneCount;
            if (m == &atMethod) return &sceneHandles[*static_cast<int*>(params[0])];
            if (m == &nameMethod) return *static_cast<int*>(params[0]) == sceneHandles[0] ? &strPhoto : &strEnv;
            return nullptr;
        };
        st.il2cpp.objectUnbox = [](void* p) { return p; };
        st.il2cpp.mSceneCount = &countMethod;
        st.il2cpp.mSceneAt = &atMethod;
        st.il2cpp.mSceneGetName = &nameMethod;

        struct PoseCase {
            uint32_t state;
            uint8_t owns;
            bool playing;
            float seconds;
            bool expected;
        };
        const PoseCase cases[]{
            {GAKU_STAGE_MOTION_STOPPED, 0, false, 0.0f, false},
            {GAKU_STAGE_MOTION_PREVIEW, 1, false, 0.0f, true},
            {GAKU_STAGE_MOTION_PAUSED, 1, false, 0.0f, true},
            {GAKU_STAGE_MOTION_PAUSED, 0, false, 0.0f, false},
            {GAKU_STAGE_MOTION_PAUSED, 1, false, 1.25f, true},
            {GAKU_STAGE_MOTION_PLAYING, 1, true, 0.5f, true},
        };
        poseServiceAvailable = true;
        poseAbiVersion = kGakuStageMotionPoseVersion;
        poseStructSize = sizeof(GakuStageMotionPose);
        motionOwnerScene = 17;
        motionHas = true;
        for (int32_t pOwner : {0, 17}) {
            poseOwnerScene = pOwner;
            for (bool direct : {false, true}) {
                motionPhotoOnly = direct;
                activeScene = direct ? 17 : 19;
                sceneCount = direct ? 1 : 2;
                for (const auto& c : cases) {
                    for (bool trackCam : {false, true}) {
                        posePlaybackState = c.state;
                        poseOwnsActorPose = c.owns;
                        poseTrackCamera = trackCam ? 1u : 0u;
                        motionPlaying = c.playing;
                        motionPlaybackSeconds = c.seconds;
                        motionTrackCamera = trackCam;
                        readPoseCount = 0;
                        StageTick(nullptr, 0.016f);
                        assert(readPoseCount == 1);
                        assert(st.motionOwnsActorPose == c.expected);
                    }
                }
            }
        }
        // Direct Photography with an additive env_3d_* loaded but inactive (activeScene == 17, photoOnly == true).
        sceneCount = 2;
        activeScene = 17;
        motionPhotoOnly = true;
        poseOwnerScene = 0;
        for (uint32_t state : {GAKU_STAGE_MOTION_PREVIEW, GAKU_STAGE_MOTION_PAUSED, GAKU_STAGE_MOTION_PLAYING}) {
            posePlaybackState = state;
            poseOwnsActorPose = 1;
            motionPlaying = (state == GAKU_STAGE_MOTION_PLAYING);
            motionPlaybackSeconds = 0.0f;
            readPoseCount = 0;
            StageTick(nullptr, 0.016f);
            assert(readPoseCount == 1 && st.motionOwnsActorPose);
        }

        // Mismatched pose.ownerScene must return false and must NOT leak through legacy fallback.
        posePlaybackState = GAKU_STAGE_MOTION_PLAYING;
        poseOwnsActorPose = 1;
        poseOwnerScene = 99;
        motionPlaying = true;
        motionPlaybackSeconds = 1.25f;
        for (bool direct : {false, true}) {
            motionPhotoOnly = direct;
            activeScene = direct ? 17 : 19;
            motionOwnerScene = 17;
            StageTick(nullptr, 0.016f);
            assert(!st.motionOwnsActorPose);
        }
        poseOwnerScene = 0;

        // Mismatched stageInput.ownerScene must not grant Motion actor pose ownership when pose.ownerScene == 0.
        motionPhotoOnly = false;
        activeScene = 19;
        motionOwnerScene = 99;
        StageTick(nullptr, 0.016f);
        assert(!st.motionOwnsActorPose);
        motionOwnerScene = 17;

        // Legacy fallback when gakumotion.stage-pose/v1 is unavailable (both additive background and direct Photography).
        poseServiceAvailable = false;
        for (bool direct : {false, true}) {
            motionPhotoOnly = direct;
            activeScene = direct ? 17 : 19;
            sceneCount = direct ? 1 : 2;
            motionHas = true;
            motionPlaying = false;
            motionPlaybackSeconds = 0.0f;
            motionTrackCamera = true;
            StageTick(nullptr, 0.016f);
            assert(!st.motionOwnsActorPose);

            motionPlaying = true;
            StageTick(nullptr, 0.016f);
            assert(st.motionOwnsActorPose);

            motionPlaying = false;
            motionPlaybackSeconds = 1.25f;
            StageTick(nullptr, 0.016f);
            assert(st.motionOwnsActorPose);

            motionHas = false;
            StageTick(nullptr, 0.016f);
            assert(!st.motionOwnsActorPose);
        }

        // Mismatched stageInput.ownerScene must not leak through legacy fallback either.
        motionPhotoOnly = false;
        activeScene = 19;
        sceneCount = 2;
        motionOwnerScene = 99;
        motionHas = true;
        motionPlaying = true;
        motionPlaybackSeconds = 1.25f;
        StageTick(nullptr, 0.016f);
        assert(!st.motionOwnsActorPose);

        motionPhotoOnly = false;
        activeScene = 17;
        sceneCount = 2;
        motionOwnerScene = 17;
        poseOwnerScene = 0;
        poseServiceAvailable = true;
        motionHas = true;
        std::cout << "PASS StageTick honors gakumotion.stage-pose/v1 across all 5 states and falls back cleanly.\n";
    }

    // 5. ExternalPerformance::Camera full rollback on failure
    {
        using namespace external_cam_mock;
        UnityIl2CppBridge extIl{};
        InitBridge(extIl);
        StageFreeCamera fc;
        fc.Init(host);
        assert(fc.registered);

        auto initShow = [&](external::Show& show) {
            show.SetCameraAuthority(&fc);
            show.tracks = std::make_unique<external::Tracks>();
            external::CameraFrame key{};
            key.fov = 35.f;
            key.rotation = {0.f, 0.f, 0.f, 1.f};
            show.tracks->camera.fps = 30.f;
            show.tracks->camera.frames.push_back(key);
            show.alive = &mObjAlive;
            show.getTransform = &mGoGetTransform;
            show.getPos = &mTrGetPos;
            show.setPos = &mTrSetPos;
            show.getRot = &mTrGetRot;
            show.setRot = &mTrSetRot;
            show.getFov = &mCamGetFov;
            show.setFov = &mCamSetFov;
            show.getSize = &mCamGetSize;
            show.setSize = &mCamSetSize;
            show.getOrtho = &mCamGetOrtho;
            show.setOrtho = &mCamSetOrtho;
        };
        auto assertRolledBack = [&](const external::Show& show) {
            assert(sourceCamEnabled);
            assert(sourceBrainEnabled);
            assert(canvasWorldCam == &sourceCam);
            assert(outputGoDestroyed);
            assert(liveHandles.empty());
            assert(!show.view.camera && !show.view.transform);
            assert(!show.output.Output(extIl) && !show.output.Visible());
            assert(fc.outputLease == 0 && activeLeaseId == 0);
        };

        // Case A: getTransform fails after output.Show()
        {
            ResetState();
            external::Show show;
            initShow(show);
            failGetTransform = true;
            show.Camera(extIl, 0.0f);
            assert(show.issue == "摄影相机未就绪");
            assertRolledBack(show);
        }

        // Case B: il.gcNew fails for view.transform after getTransform succeeds
        {
            ResetState();
            external::Show show;
            initShow(show);
            failGcNewTarget = &outputTransform;
            show.Camera(extIl, 0.0f);
            assert(show.issue == "舞台相机句柄分配失败");
            assertRolledBack(show);
        }

        // Case C: SyncTargets fails on a subsequent tick after initial Camera() succeeded
        {
            ResetState();
            external::Show show;
            initShow(show);
            show.Camera(extIl, 0.0f);
            assert(show.issue.empty());
            assert(show.view.camera && show.view.transform);
            assert(!sourceCamEnabled && !sourceBrainEnabled);
            assert(canvasWorldCam == &outputCam);
            assert(fc.outputLease != 0 && activeLeaseId == fc.outputLease);

            failSyncTargets = true;
            show.Camera(extIl, 0.1f);
            assert(show.issue == "外部舞台相机同步失败，已交还摄影相机");
            assertRolledBack(show);
        }

        fc.Shutdown();
        std::cout << "PASS ExternalPerformance::Camera performs full rollback on getTransform, gcNew, and SyncTargets failures.\n";
    }
    return 0;
}
