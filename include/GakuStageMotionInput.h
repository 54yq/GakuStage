#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>

// Shared with GakuMotion. Unity pointers are borrowed for this main-thread call.
inline constexpr char kGakuStageMotionInputService[] = "gakumotion.stage-input/v1";
inline constexpr uint32_t kGakuStageMotionInputVersion = 1;
inline constexpr char kGakuStageMotionPoseService[] = "gakumotion.stage-pose/v1";
inline constexpr uint32_t kGakuStageMotionPoseVersion = 1;

enum GakuStageMotionPlaybackState : uint32_t {
    GAKU_STAGE_MOTION_STOPPED = 0u,
    GAKU_STAGE_MOTION_PLAYING = 1u,
    GAKU_STAGE_MOTION_PAUSED = 2u,
    GAKU_STAGE_MOTION_PREVIEW = 3u,
};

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

struct GakuStageMotionPose {
    uint32_t abiVersion;
    uint32_t structSize;
    uint32_t playbackState;     /* GakuStageMotionPlaybackState */
    uint32_t drivingActorCount; /* Valid entries in drivingActors (0..8) */
    uint8_t ownsActorPose;      /* 1 while Motion is actively writing actor transforms */
    uint8_t hasMotion;
    uint8_t cameraOwned;
    uint8_t trackCamera;
    int32_t ownerScene;         /* Active Photography owner scene handle (0 if none) */
    void* drivingActors[8];
};

struct GakuStageMotionInputV1 {
    uint32_t abiVersion;
    uint32_t structSize;
    bool (*read)(GakuStageMotionInput* output);
};

struct GakuStageMotionPoseV1 {
    uint32_t abiVersion;
    uint32_t structSize;
    bool (*read)(GakuStageMotionPose* output);
};

static_assert(std::is_trivially_copyable_v<GakuStageMotionPose>);
static_assert(offsetof(GakuStageMotionPose, ownerScene) == 20);
static_assert(sizeof(void*) != 8 || sizeof(GakuStageMotionPose) == 88);
static_assert(sizeof(GakuStageMotionPoseV1) == 16);
