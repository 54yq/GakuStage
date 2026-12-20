#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>

int main() {
    using Runner = GakuStage::LiveBundleMountRunner;
    using Phase = GakuStage::StageVenueSession::Phase;
    using Action = Runner::SceneAction;
    static GakuStage::StageRuntimeState state;
    std::string error;
    assert(!state.PlaybackLoop());
    assert(GakuMotion::jsonlite::ParseText(R"({"venueEffects":true})", state.performanceProfile, error));
    assert(state.PlaybackLoop());
    state.performanceAudioVersion="ending-001-hski-all-002";
    assert(!state.PlaybackLoop());
    state.PlaybackLoop()=true;
    state.performanceAudioVersion.clear();
    assert(GakuMotion::jsonlite::ParseText(R"({"hifActorDuration":22.03})", state.performanceProfile, error));
    assert(state.PlaybackLoop());
    state.PlaybackLoop()=false;
    state.performanceProfile={};
    assert(state.PlaybackLoop());
    Runner r;
    r.externalVenue=true;
    assert(r.NextSceneAction()==Action::Reject);
    r.photographyOwner=7;
    assert(r.NextSceneAction()==Action::RemoveRoom);
    r.venue.phase=Phase::Vacant;
    r.venue.owner=7;
    assert(r.NextSceneAction()==Action::Load);
    r.venue={};
    r.photographyOwner=0;
    r.externalVenue=false;
    r.independentLive=true;
    assert(r.NextSceneAction()==Action::Reject);
    r.photographyOwner=7;
    assert(r.NextSceneAction()==Action::RemoveRoom);
    for(auto phase : {Phase::Removing,Phase::Vacant,Phase::Environment,Phase::Live,Phase::Restoring,Phase::Broken}){
        r.venue.phase=phase;
        r.venue.owner=7;
        assert(r.NextSceneAction()==(phase==Phase::Vacant ? Action::Load : Action::Reject));
        r.venue.owner=8;
        assert(r.NextSceneAction()==Action::Reject);
        r.venueFailure="error";
        r.RequestMount("new.bundle");
        assert(r.pendingBundlePath=="new.bundle" && !r.venueFailure);
        r.RequestUnmount(true);
        assert(r.pendingBundlePath.empty() && r.wantUnmount);
    }
    r.replaceBackground=false;
    r.venue.phase=Phase::Vacant;
    r.venue.owner=7;
    assert(r.NextSceneAction()==Action::Reject);
    r.independentLive=false;
    assert(r.NextSceneAction()==Action::Load); // companion timeline
    std::puts("strict mount routing OK");
}
