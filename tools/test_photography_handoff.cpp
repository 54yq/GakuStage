#include "PhotographyHandoff.hpp"
#include <cassert>
#include <cstdio>
using namespace GakuStage;
int main() {
    PhotographyHandoff h;
    h.Read({}, 7);
    assert(!h.Blocked(11,1));
    assert(h.Blocked(0,0));
    static int calls;
    GakuStageMotionInputV1 rc5{1,sizeof(GakuStageMotionInputV1), [](GakuStageMotionInput* out) {
        *out = {};
        return ++calls == 1;
    }};
    h.Read(rc5,7);
    assert(!h.Blocked(11,1) && calls == 1);
    h.Read(rc5,7);
    assert(std::string_view(h.Blocked(11,1)) == "motion-read-failed");
    rc5.read = [](GakuStageMotionInput* out) { out->photography=true; out->ownerScene=8; return true; };
    h.Read(rc5,7);
    assert(std::string_view(h.Blocked(11,1)) == "motion-owner-mismatch");
    h.Read(rc5,8);
    assert(!h.Blocked(11,1));
    assert(std::string_view(h.Blocked(0,2)) == "ambiguous-environment");
    constexpr auto noon=L"env_3d_adv_riverbed-00-00-noon";
    assert(RoomPair::Variants(noon,L"env_3d_adv_riverbed-00-00-evening"));
    assert(RoomPair::Variants(L"env_3d_adv_danceroom-00-00-night",L"env_3d_adv_danceroom-00-00-noon"));
    assert(!RoomPair::Variants(noon,L"env_3d_adv_danceroom-00-00-night"));
    assert(!RoomPair::Variants(noon,noon));
    RoomPair rooms;
    rooms.Add(11); rooms.Add(12);
    assert(rooms.Select(0,1,0)==11 && rooms.Select(0,0,1)==12);
    assert(rooms.Select(11,1,0)==11 && !rooms.Select(12,1,0));
    assert(!rooms.Select(0,1,1) && !rooms.Select(0,0,0) && !rooms.Select(0,-1,1));
    rooms.Add(13);
    assert(!rooms.Select(0,1,0));
    puts("PhotographyHandoff OK");
}
