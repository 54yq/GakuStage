#pragma once
#include <cstdint>
// Slots are identified by Unity's NativeList header, never by cast order alone.
struct StageSwingSlot {
    const void* list{};
    unsigned bytes{};
    unsigned char binding[1024]{};
};
struct StageSwingPolicy {
    uint32_t size=sizeof(StageSwingPolicy), mode{},hz=60,interpolate=1,warm=1,seek{};
    StageSwingSlot slots[3]{};
};
struct StageSwingStats {
    uint64_t matches{},steps{},holds{},repaired{},warmSteps{},invalid{},duplicates{};
    unsigned available{},smooth{},bound{};
};
using StageSwingFn=bool(*)(const StageSwingPolicy*,StageSwingStats*);

