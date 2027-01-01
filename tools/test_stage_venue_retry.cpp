#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>

static void TestExamAssets(const std::filesystem::path& assets) {
    using namespace GakuStage;
    auto& runtime=State();
    runtime.assetsDir=assets.wstring();
    runtime.pluginsDir=assets.parent_path().parent_path().wstring();
    stageResources.Bind(runtime.assetsDir);
    struct Candidate { int id; bool ready, primary; };
    auto eligible=[](const Candidate& a){return a.ready;};
    auto primary=[](const Candidate& a){return a.primary;};
    const std::array<Candidate,3> roster{{{-100,false,true},{101,true,false},{-73006,true,true}}};
    for (int i=0;i<7;++i) {
        const auto id=i==6 ? std::string("env_3d_prod_hifstage-00-00-noon") :
            i==5 ? std::string("env_3d_live_audition-00-00-noon") :
            i==4 ? std::string("env_3d_live_courtyard-00-00-noon") :
            "env_3d_prod_audition-0"+std::to_string(i)+"-00-noon";
        assert(MountNativeStageVersion(id.c_str(),"",{},{},{},"sud_bgm_produce_2nd-audition-001"));
        constexpr const char* timelines[]={"exam-actor-nia-00.bundle","exam-actor-nia-01.bundle",
            "env_3d_live_audition-00-00-noon-venue-effects.bundle",
            "env_3d_live_audition-00-00-noon-exam-veryhard-venue-effects.bundle","exam-actor-mid-00.bundle",
            "-venue-effects.bundle","-actor-stage-timeline.bundle"};
        assert(runtime.roarBundle.ends_with(timelines[i]));
        const bool battle=i==2 || i==3 || i==5 || i==6;
        assert(runtime.performanceProfile.BoolPath("nativeLightingMaster",false)==battle);
        assert(runtime.performanceProfile.BoolPath("offscreenMonitor",false)==battle);
        auto& clock=runtime.hifActor;
        assert(runtime.ExamActorTrack() && clock.autoCastPending);
        assert(!clock.ChooseOnce(std::array<Candidate,0>{},eligible,primary));
        assert(!clock.ChooseOnce(roster,eligible,primary));
        assert(clock.autoCastPending && clock.ChooseOnce(roster,eligible,primary)==-73006);
        assert(clock.Retry(-73006));
        assert(!clock.ChooseOnce(roster,eligible,primary));
        assert(clock.ChooseOnce(roster,eligible,primary)==-73006);
        clock.Confirm(-73006,false);
        assert(clock.autoCastPending);
        clock.Confirm(-73006,true);
        assert(!clock.ChooseOnce(roster,eligible,primary));
        clock.autoCastPending=true;
        assert(!clock.ChooseOnce(roster,eligible,[](const auto&){return false;}));
        assert(clock.ChooseOnce(roster,eligible,[](const auto&){return false;})==101);
        clock.autoCastPending=false;
        assert(!clock.Retry(101));
        assert(!clock.ChooseOnce(roster,eligible,primary));
        clock={};
        clock.autoCastPending=true;
        for(int n=1;n<=4;++n){
            clock.candidate=-81030;
            assert(clock.Retry(-81030)==(n<4));
        }
        assert(!clock.autoCastPending);
        runtime.performanceCast[0]=-81030;
        runtime.timeSeconds=12.5f;
        assert(runtime.SwitchExamMusic("sud_bgm_produce_audition-02"));
        assert(!runtime.SwitchExamMusic("sud_bgm_produce_missing"));
        assert(runtime.examMusic=="sud_bgm_produce_audition-02" && FindExamCue(runtime.examMusic) && !runtime.roarAudio.Ready());
        assert(runtime.SwitchExamMusic("") && !runtime.roarAudio.Ready());
        assert(runtime.SwitchExamMusic("sud_bgm_produce_2nd-audition-001"));
        assert(runtime.timeSeconds==12.5f && runtime.performanceCast[0]==-81030);
        assert(runtime.performanceProfile.Find("hifActorMarks")->Size()==(i==6?5:3));
        assert(runtime.performanceProfile.Find("hifActorMotions")->Size()==4);
        assert(runtime.PlaybackLoop());
    }
    std::string error;
    const auto hif="env_3d_prod_hifstage-00-00-noon";
    assert(ReadStageProfile(NativeProfilePath(hif,""),hif,runtime.performanceProfile,error));
    assert(runtime.ExamActorTrack());
    const auto nia="env_3d_live_audition-00-00-noon";
    const std::string second=std::string(hif)+"-exam-final02";
    assert(!MountNativeStageVersion(second.c_str(),"ending-001-hski-all-002"));
    assert(!MountNativeStageVersion((std::string(hif)+"-exam-final03").c_str(),""));
    for (const auto& id : {second,std::string(hif),second}) {
        const bool next=id==second;
        assert(MountNativeStageVersion(id.c_str(),"",{},{},{},next ?
            "sud_bgm_produce_3rd-final-audition-09" : "sud_bgm_produce_3rd-final-audition-01"));
        assert(runtime.activeStageId==id && runtime.activeAssetKey==hif);
        assert(runtime.roarBundle.ends_with(id+"-actor-stage-timeline.bundle"));
        assert(runtime.hifActor.autoCastPending && runtime.PlaybackLoop());
        const auto& profile=runtime.performanceProfile;
        assert(profile.Find("hifActorMarks")->Size()==(next?1:5));
        assert(profile.Find("hifActorMotions")->Size()==4);
        assert(std::abs(profile.FloatPath("hifActorDuration",0)-(next?26.466667:22.033333))<.001);
        assert(std::abs(profile.FloatPath("durationSeconds",0)-(next?26.5:22.066667))<.001);
        assert(runtime.SwitchExamMusic(""));
    }
    for (const auto* suffix : {"-exam-easy","-exam-hard","-exam-veryhard",""}) {
        const auto id=std::string(nia)+suffix;
        assert(MountNativeStageVersion(id.c_str(),""));
        assert(runtime.activeStageId==id && runtime.activeAssetKey==nia);
        assert(runtime.roarBundle.ends_with(id+"-venue-effects.bundle"));
        assert(runtime.ExamActorTrack() && runtime.hifActor.autoCastPending);
    }
    const std::string common="env_3d_prod_audition-02-00-noon";
    const std::string veryHard="env_3d_prod_audition-03-00-noon";
    assert(!MountNativeStageVersion((common+"-exam-veryhard").c_str(),""));
    assert(!MountNativeStageVersion((veryHard+"-exam-easy").c_str(),""));
    for (const auto* suffix : {"-exam-easy","-exam-hard","","-exam-veryhard","-exam-easy"}) {
        const bool highest=std::string_view(suffix)=="-exam-veryhard";
        const auto id=highest?veryHard:common+suffix;
        assert(MountNativeStageVersion(id.c_str(),""));
        assert(runtime.activeStageId==id && runtime.activeAssetKey==(highest?veryHard:common));
        assert(runtime.roarBundle.ends_with(std::string(nia)+suffix+"-venue-effects.bundle"));
        const auto& p=runtime.performanceProfile;
        assert(p.BoolPath("nativeLightingMaster",false) && p.BoolPath("offscreenMonitor",false));
        assert(std::abs(p.FloatPath("durationSeconds",0)-72.466667)<.001);
        assert(runtime.ExamActorTrack() && runtime.hifActor.autoCastPending && runtime.PlaybackLoop());
    }
    for (const auto* id : {"env_3d_live_courtyard-00-00-evening","env_3d_live_courtyard-00-01-noon"}) {
        assert(MountNativeStageVersion(id,""));
        assert(runtime.activeStageId==id && runtime.activeAssetKey==id);
        assert(runtime.ExamActorTrack() && runtime.hifActor.autoCastPending);
        assert(runtime.roarBundle.ends_with(std::string_view(id).ends_with("evening") ?
            "exam-actor-fin-00.bundle" : "exam-actor-hif-00.bundle"));
    }
    assert(ReadStageProfile(NativeProfilePath(nia,"-ending-001-hski-all-002"),nia,runtime.performanceProfile,error));
    assert(!runtime.ExamActorTrack());
    std::puts("Exam actor selection, re-entry, HIF and ending separation OK");
    assert(!MountNativeStageVersion("env_3d_prod_audition-00-00-noon","",{},{},{},"../other"));
    for (auto& cue : ExamCues) assert(FindExamCue(cue.name)==&cue);
    std::puts("Exam mounts and native cue selection OK");
}

// test_exam_release.py supplies an isolated tree with two modified base files.
// A custom first battle or normal screen must not block a sibling selector.
static void TestExamSelectors(const std::filesystem::path& assets) {
    using namespace GakuStage;
    const auto plugins=assets.parent_path().parent_path();
    assert(assets==plugins/"GakuStage"/"Assets");
    auto accepts=[&](const std::string& key) {
        StageOctoCacheRepair repair;
        assert(repair.Start(assets,plugins,true,key));
        for (int i=0; i<500 && repair.Preparing(); ++i) Sleep(10);
        assert(!repair.Preparing());
        return repair.Status().find(R"("error":"")")!=std::string::npos;
    };
    const std::string hif="env_3d_prod_hifstage-00-00-noon";
    const std::string nia="env_3d_live_audition-00-00-noon";
    assert(!accepts(hif) && accepts(hif+"-exam-final02"));
    assert(!accepts(nia));
    const std::string common="env_3d_prod_audition-02-00-noon";
    assert(!accepts(common) && accepts(common+"-exam-easy") && accepts(common+"-exam-hard"));
    assert(accepts("env_3d_prod_audition-03-00-noon"));
    for (auto suffix : {"easy","hard","veryhard"}) assert(accepts(nia+"-exam-"+suffix));
    std::puts("Exam sibling preparations isolated from custom base files OK");
}

static void TestVenueProbes() {
    using namespace GakuStage;
    static LiveBundleMountRunner runner;
    UnityIl2CppBridge il{};
    LiveBundleMountRunner::VenueHost host{runner, il, nullptr};
    static int probes=272, cells=0, calls=0;
    static bool fail=false;
    assert(!host.RefreshProbes(7).rebuilt);
    il.domainGet=[]()->void* { return &probes; };
    il.domainGetAssemblies=[](void* domain,size_t* count) {
        static void* assembly=domain;
        *count=1;
        return &assembly;
    };
    il.assemblyGetImage=il.objectUnbox=[](void* p){return p;};
    il.classFromName=[](void* image,const char*,const char*){return image;};
    il.classGetMethod=[](void*,const char* name,int argc)->void* {
        assert(!argc); return const_cast<char*>(name);
    };
    il.runtimeInvoke=[](void* method,void* object,void** args,void** error)->void* {
        std::string_view key(static_cast<char*>(method));
        assert(!args);
        if(key=="get_lightProbes"){assert(!object); return &probes;}
        if(key=="get_count"){assert(object==&probes); return &probes;}
        if(key=="get_cellCount"){assert(object==&probes); return &cells;}
        assert(key=="Tetrahedralize" && !object);
        ++calls;
        if(fail) *error=&cells;
        else cells=1000;
        return nullptr;
    };
    auto state=host.RefreshProbes(7);
    assert(state.rebuilt && state.count==272 && state.cellsBefore==0 && state.cellsAfter==1000 && calls==1);
    probes=0;
    assert(!host.RefreshProbes(8).rebuilt && calls==1);
    probes=968; fail=true;
    assert(!host.RefreshProbes(9).rebuilt && calls==2);
    il.runtimeThread=GetCurrentThreadId()+1;
    assert(!host.RefreshProbes(9).rebuilt && calls==2);
}

int main(int argc,char** argv) {
    TestVenueProbes();
    if(argc==3 && std::string_view(argv[1])=="--exam-selectors")
        TestExamSelectors(std::filesystem::absolute(argv[2]));
    else if(argc==3)TestExamAssets(std::filesystem::absolute(argv[2]));
    using Runner = GakuStage::LiveBundleMountRunner;
    using Phase = GakuStage::StageVenueSession::Phase;
    using Action = Runner::SceneAction;
    static GakuStage::StageRuntimeState state;
    {
        auto& live=state.liveCast;
        std::array<int,3> cast{};
        struct Actor {int id; bool ready;};
        std::vector<Actor> actors;
        auto pick=[&]{return live.Select(cast,actors,[](size_t i){return i!=1;},
            [](size_t,const Actor& a){return a.ready;});};
        live.Begin(true,false,"");
        assert(!pick() && live.pending);
        actors={{-10,false},{-12,true},{-13,true}};
        assert(pick() && cast[0]==-12 && !cast[1] && cast[2]==-13);
        cast={};
        assert(live.Retry() && pick());
        live.pending=false;
        cast={};
        assert(!pick()); // manual clear stays empty
        live.Begin(true,false,"vocal-hski");
        assert(pick()); // same stage re-entry
        cast={};
        for(int i=0;i<3;++i)assert(live.Retry());
        assert(!live.Retry() && !pick());
        live.Begin(true,false,"ending-001-hski-all-002");
        assert(!pick() && !live.managed);
        live.Begin(true,true,"");
        assert(!pick());
        live.Begin(false,false,"");
        assert(!pick());
        live.Begin(true,false,"");
        cast[0]=-13;
        assert(!pick() && cast[0]==-13 && !live.pending);
        std::puts("Live initial cast OK");
    }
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
