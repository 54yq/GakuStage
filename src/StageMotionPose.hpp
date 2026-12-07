#pragma once
#include "../include/GakuStageMotionInput.h"
#include "../include/GkJsonLite.hpp"

namespace GakuStage {
enum class MotionPose { Idle, Busy, Unknown };

inline MotionPose StageMotionPose(const GakuStageMotionInput& input,
                                  const GakuMotion::jsonlite::Value& telemetry) {
    if (input.playing) return MotionPose::Busy;
    if (!input.hasMotion) return MotionPose::Idle;
    // Motion telemetry uses Stopped=0, Playing=1, Paused=2, Preview=3.
    const auto* state = telemetry.FindPath("result.player.state");
    if (!state || !state->IsNumber()) return MotionPose::Unknown;
    const auto value = state->AsDouble(-1);
    if (value == 0) return MotionPose::Idle;
    if (value == 1 || value == 2 || value == 3) return MotionPose::Busy;
    return MotionPose::Unknown;
}
}
