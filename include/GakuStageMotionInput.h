#pragma once
#include <cstdint>

// Shared with GakuMotion. Unity pointers are borrowed for this main-thread call.
inline constexpr char kGakuStageMotionInputService[] = "gakumotion.stage-input/v1";
inline constexpr uint32_t kGakuStageMotionInputVersion = 1;

struct GakuStageMotionInput {
    uint64_t session;
    int32_t ownerScene;
    int32_t backgroundScene;
    bool photography;
    bool hasMotion;
    bool playing;
    bool trackCamera;
    float playbackSeconds;
    float sourceSeconds;
    void* primaryActor;
};

struct GakuStageMotionInputV1 {
    uint32_t abiVersion;
    uint32_t structSize;
    bool (*read)(GakuStageMotionInput* output);
};
