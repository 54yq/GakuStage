#pragma once

#include "../include/GakuStageApi.h"
#include <array>
#include <string>
#include <string_view>

namespace GakuStage {

// Components inside native Live stages that must be disabled when mounted additively
// into a Photography scene so they do not hijack camera, audio, or UI input.
inline constexpr std::array<std::string_view, 4> kConflictingLiveComponents = {
    "UnityEngine.Camera",
    "UnityEngine.AudioListener",
    "UnityEngine.EventSystems.EventSystem",
    "UnityEngine.Rendering.Volume",
};

// Default Phase 2 verification target ("Hajime" / All-001 standard daytime Live stage).
inline constexpr char kDefaultVerificationStageKey[] = "env_3d_live_all001-00-noon";

enum class MountPhase : int32_t {
    Idle = 0,
    ResolvingAsset = 1,
    LoadingAdditiveScene = 2,
    SanitizingScene = 3,
    HidingNativePhotoBackground = 4,
    Active = 5,
    RestoringNativePhotoBackground = 6,
    UnloadingAdditiveScene = 7,
    Failed = -1,
};

struct NativeStageMountController {
    MountPhase phase = MountPhase::Idle;
    std::string requestedAssetKey;
    std::string lastError;
    int32_t mountedSceneHandle = 0;
    bool nativeBackgroundHidden = false;

    bool BeginMount(const std::string& assetKey) {
        if (assetKey.empty()) {
            lastError = "Empty stage asset key.";
            phase = MountPhase::Failed;
            return false;
        }
        requestedAssetKey = assetKey;
        lastError.clear();
        phase = MountPhase::ResolvingAsset;
        return true;
    }

    void BeginUnmount() {
        if (phase == MountPhase::Idle) return;
        phase = nativeBackgroundHidden
            ? MountPhase::RestoringNativePhotoBackground
            : MountPhase::UnloadingAdditiveScene;
    }

    // Called from GakuLoader's Unity onTick callback once host hooks are bound.
    GakuStageMountStatus StepOnUnityTick(bool inPhotographyScene) {
        if (!inPhotographyScene && phase != MountPhase::Idle) {
            // Auto-cleanup when user leaves Photography scene.
            phase = MountPhase::Idle;
            mountedSceneHandle = 0;
            nativeBackgroundHidden = false;
            return GAKU_STAGE_STATUS_IDLE;
        }

        switch (phase) {
            case MountPhase::Idle:
                return GAKU_STAGE_STATUS_IDLE;
            case MountPhase::ResolvingAsset:
                // Next step: resolve Octo local bundle / Addressables key and open AssetBundle.
                phase = MountPhase::LoadingAdditiveScene;
                return GAKU_STAGE_STATUS_LOADING;
            case MountPhase::LoadingAdditiveScene:
                // Next step: SceneManager.LoadSceneAsync(sceneName, LoadSceneMode.Additive).
                phase = MountPhase::SanitizingScene;
                return GAKU_STAGE_STATUS_LOADING;
            case MountPhase::SanitizingScene:
                // Next step: disable kConflictingLiveComponents on additive scene root objects.
                phase = MountPhase::HidingNativePhotoBackground;
                return GAKU_STAGE_STATUS_LOADING;
            case MountPhase::HidingNativePhotoBackground:
                nativeBackgroundHidden = true;
                phase = MountPhase::Active;
                return GAKU_STAGE_STATUS_LOADED;
            case MountPhase::Active:
                return GAKU_STAGE_STATUS_LOADED;
            case MountPhase::RestoringNativePhotoBackground:
                nativeBackgroundHidden = false;
                phase = MountPhase::UnloadingAdditiveScene;
                return GAKU_STAGE_STATUS_LOADING;
            case MountPhase::UnloadingAdditiveScene:
                mountedSceneHandle = 0;
                requestedAssetKey.clear();
                phase = MountPhase::Idle;
                return GAKU_STAGE_STATUS_IDLE;
            case MountPhase::Failed:
            default:
                return GAKU_STAGE_STATUS_FAILED;
        }
    }
};

}  // namespace GakuStage
