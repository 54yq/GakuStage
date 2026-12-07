#pragma once
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

constexpr uint32_t kGakuStageApiVersion = 1;

enum GakuStageSourceKind : int32_t {
    GAKU_STAGE_SOURCE_NONE = 0,
    GAKU_STAGE_SOURCE_NATIVE_LIVE = 1,
    GAKU_STAGE_SOURCE_EXTERNAL_BUNDLE = 2,
};

enum GakuStageMountStatus : int32_t {
    GAKU_STAGE_STATUS_IDLE = 0,
    GAKU_STAGE_STATUS_LOADED = 1,
    GAKU_STAGE_STATUS_LOADING = 2,
    GAKU_STAGE_STATUS_FAILED = -1,
};

struct GakuStageStatusSnapshot {
    uint32_t apiVersion;
    int32_t sourceKind;
    int32_t mountStatus;
    bool enabled;
    bool followMotionClock;
    bool gradeEnabled;
    bool actorAmbientEnabled;
    bool contactShadowsEnabled;
    float timeSeconds;
    float durationSeconds;
    float shadowSize;
    float offsetX;
    float offsetY;
    float offsetZ;
    float yawDegrees;
    char activeStageId[128];
    char activeAssetKey[160];
};

// Cross-plugin service interface exposed by GakuStage.dll to GakuActors.dll / GakuMotion.dll
struct GakuStageServiceV1 {
    uint32_t apiVersion;
    bool (*MountNativeStage)(const char* assetKey);
    bool (*MountExternalBundle)(const char* bundlePath);
    bool (*UnmountStage)();
    bool (*GetStatus)(GakuStageStatusSnapshot* outSnapshot);
    void (*PushMotionClock)(float playbackSeconds, bool isPlaying);
};

#ifdef __cplusplus
}
#endif
