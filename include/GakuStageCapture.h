// SPDX-License-Identifier: MIT
// Optional game-window capture. Each call uses a fresh Loader query.
// UTF-8 strings. Input pointers are borrowed for the duration of the call.
#pragma once
#include "GakuPlugin.h"
#include <stdint.h>

#define GAKU_STAGE_CAPTURE_SERVICE "gakustage.capture/v1"
#define GAKU_STAGE_CAPTURE_VERSION 1u

struct GakuStageCaptureStateV1 {
    uint32_t abiVersion, structSize;
    uint64_t ticket; // Owner only. Zero for idle or another owner's job.
    uint32_t busy, whole;
    double elapsed;
    uint64_t encoded, repeats;
    char phase[32]; // idle, busy, preparing, starting, recording, finishing, photo
    char message[1024], path[4096], photoPath[4096];
};

struct GakuStageCaptureServiceV1 {
    uint32_t abiVersion, structSize;
    // status, start, stop, photo, openMovie, openPhoto. Only start/photo
    // issue tickets. A successful stop drains asynchronously, keeping busy set.
    GakuStatus (*command)(const char* op, uint64_t ticket, const char* optionsJson,
                          GakuStageCaptureStateV1* out);
    // Heartbeat on the game thread. One play request when ready for a whole
    // take. Confirm after Motion started its own transport. Never drives Stage.
    // GAKU_E_CONFLICT for a stale or completed ticket.
    GakuStatus (*update)(uint64_t ticket, uint32_t playing, uint32_t* requestPlay);
};
