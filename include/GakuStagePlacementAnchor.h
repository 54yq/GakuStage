// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

inline constexpr char kGakuStagePlacementAnchorService[] = "gakustage.placement-anchor/v1";
inline constexpr uint32_t kGakuStagePlacementAnchorVersion = 1;

enum GakuStagePlacementAnchorMode : uint32_t {
    GAKU_STAGE_ANCHOR_NONE = 0u,
    GAKU_STAGE_ANCHOR_STAGE_MARK = 1u,
};

struct GakuStagePlacementAnchor {
    uint32_t abiVersion;    // kGakuStagePlacementAnchorVersion (1)
    uint32_t structSize;    // sizeof(GakuStagePlacementAnchor) (56)
    uint32_t mode;          // GakuStagePlacementAnchorMode
    int32_t ownerScene;     // Active Photography owner scene handle (0 if none)
    uint64_t stageRevision; // Monotonic revision bumped on state/anchor changes
    float position[3];      // Stage world anchor position
    float rotation[4];      // Stage world unit quaternion (x, y, z, w)
    uint8_t followStage;    // 1 = follow stage placement, 0 = photography placement
    uint8_t valid;          // 1 iff active finite STAGE_MARK anchor
    uint8_t reserved[2];
};

struct GakuStagePlacementAnchorV1 {
    uint32_t abiVersion;
    uint32_t structSize;
    bool (*read)(GakuStagePlacementAnchor* output);
};

static_assert(std::is_trivially_copyable_v<GakuStagePlacementAnchor>);
static_assert(sizeof(GakuStagePlacementAnchor) == 56);
static_assert(offsetof(GakuStagePlacementAnchor, ownerScene) == 12);
static_assert(offsetof(GakuStagePlacementAnchor, stageRevision) == 16);
static_assert(offsetof(GakuStagePlacementAnchor, position) == 24);
static_assert(offsetof(GakuStagePlacementAnchor, rotation) == 36);
static_assert(offsetof(GakuStagePlacementAnchor, followStage) == 52);
static_assert(offsetof(GakuStagePlacementAnchor, valid) == 53);
static_assert(sizeof(GakuStagePlacementAnchorV1) == 16);
