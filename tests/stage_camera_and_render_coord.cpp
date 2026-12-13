// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstring>
#include <iostream>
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
uint64_t nextLeaseId = 10;
uint64_t activeLeaseId = 0;
std::string activeLeaseOwner;
void* activeLeaseCam = nullptr;
bool cameraReady = true;
bool actorsOwned = false;
int releaseCalls = 0;
int handoffConfirmCalls = 0;

GakuStatus GAKU_CALL MockCamRegister(void*, const GakuCameraProviderCallbacksV1* cb) {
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
uint32_t motionHandoffReleased = 0;
int motionHandoffRequests = 0;

bool ReadMotionState(GakuStageMotionInput* output) {
    *output = {};
    output->photography = true;
    output->ownerScene = 17;
    output->backgroundScene = 19;
    output->hasMotion = motionHas;
    output->playing = motionPlaying;
    output->trackCamera = motionTrackCamera;
    output->playbackSeconds = motionPlaybackSeconds;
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

    // 3. StageTick does not treat stopped motion.trackCamera as actor pose ownership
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
        std::cout << "PASS motion.trackCamera alone does not clear Stage performer pose ownership.\n";
    }
    return 0;
}
