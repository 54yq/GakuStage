// SPDX-License-Identifier: MIT
#include <cassert>
#include <iostream>
#include "GakuStagePlugin.cpp"

namespace {
int sceneManager;
int activeMethod;
int nameMethod;
int countMethod;
int sceneAtMethod;
int fileLoadMethod;
int isDoneMethod;
int sceneHandles[]{17, 19};
int active = sceneHandles[0];
int count = 2;
int loadCount = 0;
int motionReads = 0;
int mockOperation;
bool ready = false;
bool motionAvailable = true;
bool operationDone = false;
void* dummyAssembly[]{&sceneManager};

struct MockString {
    char padding[16]{};
    int32_t length{};
    wchar_t content[24]{};
};
MockString photo{ {}, 11, L"Photography" };
MockString environment{ {}, 15, L"env_3d_testroom" };

void* MockFindClass(void*, const char* ns, const char* name) {
    return std::string_view(ns) == "UnityEngine.SceneManagement" &&
           std::string_view(name) == "SceneManager" ? &sceneManager : nullptr;
}
void* MockInvoke(void* method, void*, void** params, void**) {
    if (method == &activeMethod) return &active;
    if (method == &countMethod) return &count;
    if (method == &sceneAtMethod) return &sceneHandles[*static_cast<int*>(params[0])];
    if (method == &nameMethod)
        return *static_cast<int*>(params[0]) == sceneHandles[0] ? &photo : &environment;
    if (method == &fileLoadMethod) {
        ++loadCount;
        return &mockOperation;
    }
    if (method == &isDoneMethod) return &operationDone;
    return nullptr;
}
bool ReadMotion(GakuStageMotionInput* output) {
    ++motionReads;
    *output = {};
    if (!ready) return false;
    output->photography = true;
    output->ownerScene = sceneHandles[0];
    output->backgroundScene = sceneHandles[1];
    return true;
}
GakuStatus MockQuery(void*, const char* name, uint32_t version, uint32_t size, void* output) {
    if (!motionAvailable || std::string_view(name) != kGakuStageMotionInputService) return GAKU_E_UNAVAILABLE;
    assert(version == kGakuStageMotionInputVersion && size == sizeof(GakuStageMotionInputV1));
    const GakuStageMotionInputV1 table{version, size, ReadMotion};
    std::memcpy(output, &table, sizeof(table));
    return GAKU_OK;
}

void CheckStatus(GakuStageMountStatus expected, bool waits) {
    using namespace GakuStage;
    auto& st = State();
    GakuStageStatusSnapshot snapshot{};
    assert(GetStatusImpl(&snapshot));
    assert(snapshot.mountStatus == expected);
    assert((st.motionHandoffStarted != 0) == waits);
    auto request = R"({"v":1,"id":4,"type":"request","method":"stage.status","params":{}})";
    std::vector<char> buffer(131072);
    uint32_t needed = 0;
    const auto status = WebPanel_HandleMessage(nullptr, request, static_cast<uint32_t>(buffer.size()), buffer.data(), &needed);
    if (status == GAKU_E_SIZE) {
        buffer.resize(needed);
        assert(WebPanel_HandleMessage(nullptr, request, static_cast<uint32_t>(buffer.size()), buffer.data(), &needed) == GAKU_OK);
    } else {
        assert(status == GAKU_OK);
    }
    GakuMotion::jsonlite::Value payload;
    std::string error;
    assert(GakuMotion::jsonlite::ParseText(buffer.data(), payload, error));
    assert(payload.BoolPath("result.waitingForMotionBackground", !waits) == waits);
}
}

int main() {
    using namespace GakuStage;
    assert(!GetModuleHandleW(L"GameAssembly.dll"));
    static_assert(offsetof(MockString, content) == 20);
    auto& st = State();
    st.host.queryService = MockQuery;
    st.il2cpp.ready = st.il2cpp.initialized = true;
    st.il2cpp.domainGet = []() -> void* { return &sceneManager; };
    st.il2cpp.domainGetAssemblies = [](void*, size_t* size) -> void** { *size = 1; return dummyAssembly; };
    st.il2cpp.assemblyGetImage = [](void* pointer) -> void* { return pointer; };
    st.il2cpp.classFromName = MockFindClass;
    st.il2cpp.classGetMethod = [](void* klass, const char* name, int args) -> void* {
        return klass == &sceneManager && std::string_view(name) == "GetActiveScene" && !args
            ? &activeMethod : nullptr;
    };
    st.il2cpp.runtimeInvoke = MockInvoke;
    st.il2cpp.objectUnbox = [](void* object) { return object; };
    st.il2cpp.mSceneGetName = &nameMethod;
    st.il2cpp.mSceneCount = &countMethod;
    st.il2cpp.mSceneAt = &sceneAtMethod;
    st.il2cpp.mLoadFromFileAsync = &fileLoadMethod;
    st.il2cpp.mIsDone = &isDoneMethod;
    st.il2cpp.stringNew = [](const char*) -> void* { return &photo; };
    st.il2cpp.gcNew = [](void* object, bool) { return object; };
    st.il2cpp.gcTarget = [](void* object) { return object; };
    st.il2cpp.gcFree = [](void*) {};

    // Initial tick advertises ownership (< 100 ms) before polling MotionBackgroundReady.
    assert(MountResolvedExternalBundle("probe.bundle", "probe.bundle", true, false));
    CheckStatus(GAKU_STAGE_STATUS_LOADING, false);
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, true);
    assert(motionReads == 1 && loadCount == 0 && OwnsPhotographyBackground());
    // Move past the 100 ms advertisement delay so MotionBackgroundReady is polled.
    st.motionHandoffStarted = GetTickCount64() - 150;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, true);
    assert(motionReads == 3 && loadCount == 0 && OwnsPhotographyBackground());
    // Move past the 5000 ms handoff timeout to avoid timing-dependent slow tests.
    st.motionHandoffStarted = GetTickCount64() - 5000;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_FAILED, false);
    assert(motionReads == 5 && loadCount == 0 && !OwnsPhotographyBackground());
    assert(st.runner.pendingBundlePath.empty() && st.runner.opHandle == nullptr);

    assert(MountResolvedExternalBundle("probe.bundle", "probe.bundle", true, false));
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, true);
    assert(motionReads == 6 && loadCount == 0 && OwnsPhotographyBackground());
    st.motionHandoffStarted = GetTickCount64() - 150;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, true);
    assert(motionReads == 8 && loadCount == 0 && OwnsPhotographyBackground());
    // Foreground scene selection can change within the same Photography pair.
    active = sceneHandles[1];
    ready = true;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, false);
    assert(motionReads == 10 && loadCount == 1 && OwnsPhotographyBackground());
    assert(st.runner.expectedBackground == sceneHandles[1] && st.externalOwnerScene == sceneHandles[0]);
    assert(st.runner.step == LiveBundleMountRunner::Step::OpeningBundle);
    std::cout << "PASS Stage background handoff waits before bundle load, times out with ownership released, "
                 "and proceeds after Motion acknowledgment in synthetic Photography context.\n";

    // A completed request can fail to produce an AssetBundle. The real runner
    // should clear the request and release ownership so Motion can resume.
    operationDone = true;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_FAILED, false);
    assert(motionReads == 11 && !OwnsPhotographyBackground() && !st.runner.opHandle && !st.runner.mountedSceneHandle);
    std::cout << "PASS asynchronous bundle open failure releases Stage ownership.\n";

    motionAvailable = false;
    operationDone = false;
    assert(MountResolvedExternalBundle("standalone.bundle", "standalone.bundle", true, false));
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, true);
    st.motionHandoffStarted = GetTickCount64() - 150;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, false);
    assert(motionReads == 11 && loadCount == 2 && OwnsPhotographyBackground());
    assert(UnmountStageImpl() && OwnsPhotographyBackground());
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, false);
    assert(OwnsPhotographyBackground() && st.runner.opHandle);
    operationDone = true;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_IDLE, false);
    assert(!OwnsPhotographyBackground() && !st.runner.opHandle);
    std::cout << "PASS Stage starts without Motion and keeps ownership during a cancelled pending operation.\n";

    motionAvailable = true;
    operationDone = false;
    const auto cancelWhenPhotographyChanges = [&](int owner, int background) {
        ready = false;
        assert(MountResolvedExternalBundle("old-session.bundle", "old-session.bundle", true, false));
        StageTick(nullptr, 0.016f);
        CheckStatus(GAKU_STAGE_STATUS_LOADING, true);
        assert(loadCount == 2);

        // StageTick may only observe the two valid Photography samples.
        sceneHandles[0] = owner;
        sceneHandles[1] = background;
        active = sceneHandles[0];
        ready = true;
        const int readsBeforeChange = motionReads;
        StageTick(nullptr, 0.016f);
        // Only ReadMotionPhotography may execute; MotionBackgroundReady must be skipped on handoffSceneChanged.
        const bool cancelled = loadCount == 2 && motionReads == readsBeforeChange + 1 &&
            st.mountStatus == GAKU_STAGE_STATUS_FAILED && !OwnsPhotographyBackground() &&
            !st.runner.opHandle && st.runner.pendingBundlePath.empty();
        if (!cancelled) {
            std::cerr << "FAIL pending mount crossed Photography scenes: loadCount=" << loadCount
                      << " status=" << st.mountStatus << " owns=" << OwnsPhotographyBackground()
                      << " owner=" << st.externalOwnerScene << " background=" << st.runner.expectedBackground << '\n';
        }
        return cancelled;
    };
    if (!cancelWhenPhotographyChanges(27, 19) || !cancelWhenPhotographyChanges(27, 29)) return 3;
    assert(MountResolvedExternalBundle("current-session.bundle", "current-session.bundle", true, false));
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, true);
    st.motionHandoffStarted = GetTickCount64() - 150;
    StageTick(nullptr, 0.016f);
    CheckStatus(GAKU_STAGE_STATUS_LOADING, false);
    assert(loadCount == 3 && OwnsPhotographyBackground() &&
        st.externalOwnerScene == 27 && st.runner.expectedBackground == 29);
    std::cout << "PASS owner or background changes cancel the pending request before any new load. "
                 "A fresh request in the new scene can open.\n";
}
