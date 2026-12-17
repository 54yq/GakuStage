#pragma once
#include "GakuPlugin.h"
#define GAKU_FINAL_FRAME_SERVICE "screenshotmanager.final-frame/v1"
// Borrowed ID3D11Texture2D on the game's Present thread. Do not retain,
// wait, map, or call back into this service. Detach drains in-flight calls.
typedef void (*GakuFinalFrameFn)(void*,void*);
struct GakuFinalFrameService {
    uint32_t abiVersion,structSize;
    void* context;
    GakuStatus (*attach)(void*,void*,GakuFinalFrameFn);
    void (*detach)(void*);
};
