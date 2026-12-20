#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {

struct StagePhotographyInput {
    uint64_t session{};
    int ownerScene{};
    int backgroundScene{};
    bool photography{};
    float sourceSeconds{};
    void* primaryActor{};
    int activeScene{};
    RoomPair rooms;
};

inline StagePhotographyInput ReadStagePhotography(UnityIl2CppBridge& il, int mountedStage,
                                                   int mountedTimeline, bool findActor,
                                                   int previousOwner, int previousBackground) {
    StagePhotographyInput input{};
    auto* manager = il.FindClass("UnityEngine.SceneManagement", "SceneManager");
    auto* activeMethod = manager ? il.classGetMethod(manager, "GetActiveScene", 0) : nullptr;
    const int active = activeMethod ? il.ReadValue<int>(activeMethod, nullptr) : 0;
    if (!active) return input;
    input.activeScene=active;
    // Free camera still needs the active scene when no unique Photography owner exists.
    const auto activeOnly = input;
    auto sceneName = [&](int handle) {
        void* args[]{&handle};
        return LiveBundleMountRunner::ReadString(il.Invoke(il.mSceneGetName, nullptr, args));
    };
    const auto activeName = sceneName(active);
    if (active != mountedStage && active != mountedTimeline && activeName != L"Photography" &&
        !activeName.starts_with(L"env_3d_")) return input;

    int environment = 0;
    bool previousBackgroundLoaded = false;
    bool multipleEnvironments = false;
    const int count = il.ReadValue<int>(il.mSceneCount, nullptr);
    for (int i = 0; i < count; ++i) {
        void* args[]{&i};
        const int scene = il.ReadValue<int>(il.mSceneAt, nullptr, 0, args);
        if (!scene || scene == mountedStage || scene == mountedTimeline) continue;
        const auto name = sceneName(scene);
        if (name == L"Photography") {
            if (input.ownerScene) return activeOnly;
            input.ownerScene = scene;
        } else if (name.starts_with(L"env_3d_")) {
            input.rooms.Add(scene);
            if (scene == active) input.backgroundScene = scene;
            if (scene == previousBackground) previousBackgroundLoaded = true;
            if (environment) multipleEnvironments = true;
            else environment = scene;
        }
    }
    if (!input.ownerScene) return activeOnly;
    // Motion may make an additive environment active during a handoff.
    // Keep the original environment while it is loaded in the same photography session.
    if (input.ownerScene == previousOwner && previousBackgroundLoaded)
        input.backgroundScene = previousBackground;
    else if (!input.backgroundScene && !multipleEnvironments)
        input.backgroundScene = environment;
    input.photography = true;
    input.session = static_cast<uint32_t>(input.ownerScene);
    if (!findActor) return input;

    auto* controller = il.FindClass("Campus.Common", "CampusActorController");
    if (!controller) return input;
    bool includeInactive = false;
    void* args[]{il.typeGetObject(il.classGetType(controller)), &includeInactive};
    auto* array = args[0] ? il.Invoke(il.mFindObjectsOfType, nullptr, args) : nullptr;
    auto* pin = array ? il.gcNew(array, true) : nullptr;
    if (!pin) return input;
    auto** entries = reinterpret_cast<void**>(static_cast<char*>(array) + 32);
    for (uintptr_t i = 0; i < il.arrayLength(array); ++i) {
        auto* go = entries[i] ? il.Invoke(il.mComponentGetGo, entries[i]) : nullptr;
        if (go && il.ReadSceneHandle(go) == input.ownerScene) {
            input.primaryActor = entries[i];
            break;
        }
    }
    il.gcFree(pin);
    return input;
}

} // namespace GakuStage
