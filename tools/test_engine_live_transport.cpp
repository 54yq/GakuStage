#include "../src/EngineLiveTransport.hpp"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <map>
#include <string>

struct Engine {
    std::map<std::string,int> calls;
    double now{}, initial{};
    int mode=3;
    bool playing{};
    std::string reject;
    void* classGetMethod(void*,const char* name,int) {return const_cast<char*>(name);}
    template<class T> T ReadValue(void* method,void*,T) {
        return T(std::strcmp(static_cast<char*>(method),"get_state")==0 ? double(playing) : now);
    }
    bool InvokeSetter(void* method,void*,void** args) {
        std::string key=static_cast<char*>(method);
        ++calls[key];
        if (key==reject) return false;
        if (key=="set_timeUpdateMode") mode=*static_cast<int*>(args[0]);
        else if (key=="set_initialTime") initial=*static_cast<double*>(args[0]);
        else if (key=="RebuildGraph") assert(mode==2);
        else if (key=="Play") {now=initial;playing=true;}
        else if (key=="Pause") playing=false;
        else if (key=="Resume") playing=true;
        else if (key=="set_time") now=*static_cast<double*>(args[0]);
        else assert(key=="Evaluate" && !playing);
        return true;
    }
};

struct RateEngine : Engine {
    using Handle=GakuStage::EngineLiveTransport::Handle;
    double speed=1.;
    void* FindClass(const char*,const char*) {return this;}
    bool ReadBool(void*,void*) {return true;}
    template<class T> T ReadValue(void* method,void* obj,T fallback,void** = nullptr) {
        if constexpr (std::is_same_v<T,Handle>) return Handle{this,1};
        else {
            std::string key=static_cast<char*>(method);
            if (key=="GetRootPlayableCount") return T(1);
            if (key=="GetSpeed") return T(speed);
            return Engine::ReadValue(method,obj,fallback);
        }
    }
    bool InvokeSetter(void* method,void* obj,void** args) {
        if (std::strcmp(static_cast<char*>(method),"SetSpeed")) return Engine::InvokeSetter(method,obj,args);
        speed=*static_cast<double*>(args[0]);
        assert(speed>=.96 && speed<=1.04);
        return true;
    }
};

int main() {
    using GakuStage::CatchUpLiveVisual;
    // atbm001, two windows spanning free-camera release. Audio keeps playing.
    for(double gap:{.751239,.721629}){
        const double predicted=118.439323, audio=predicted+gap;
        assert(CatchUpLiveVisual(predicted,audio,150.)==audio);
        assert(CatchUpLiveVisual(audio+.01,audio,150.)==audio+.01);
        for(bool advanced:{false,true}){
            Engine graph;
            GakuStage::EngineLiveTransport transport;
            assert(transport.Resolve(graph,&graph));
            assert(transport.Control(graph,&graph,predicted-.01,false,false));
            graph.now=advanced?audio:predicted;
            assert(transport.Control(graph,&graph,CatchUpLiveVisual(predicted,audio,150.),false,false));
            assert(graph.now==audio && graph.playing && !graph.calls["Pause"] && !graph.calls["Evaluate"]);
            assert(graph.calls["set_time"]==int(!advanced));
        }
    }
    for(double sample:{0.,9.,10.025,151.,double(NAN)})
        assert(CatchUpLiveVisual(10.,sample,150.)==10.);
    puts("Native audio: both free camera stalls caught, jitter and stale samples ignored");
    using GakuStage::LiveChildDrifted;
    for (int hz : {30, 60, 120}) {
        for (double end : {67.833333333, 12.5, 81.}) {
            for (int n = -hz; n < 8 * hz; ++n) {
                const double target = end + double(n) / hz;
                assert(!LiveChildDrifted(target, target < end ? target : end, end));
                assert(!LiveChildDrifted(target, target, 100.));
            }
        }
    }
    assert(!LiveChildDrifted(73.949669, 67.833333, 67.833333333));
    assert(LiveChildDrifted(73.95, 67.833333, 89.466667)); // real stall
    assert(LiveChildDrifted(73.95, 67.8, 67.833333));      // stopped early
    assert(LiveChildDrifted(65., 67.833333, 67.833333));   // backward seek
    assert(LiveChildDrifted(74., 67.833333, 0.));
    assert(LiveChildDrifted(74., 67.833333, NAN));
    assert(!LiveChildDrifted(74., -1., 67.833333));
    assert(!LiveChildDrifted(74., 73.75, 89.));
    assert(LiveChildDrifted(74., 73.749, 89.));
    for (double end : {18.383333, 49.616667, 65.55, 82.716667, 145.75, 177.233333}) {
        RateEngine graph;
        GakuStage::EngineLiveTransport control;
        assert(control.Resolve(graph, &graph));
        control.ResolveRate(graph, &graph);
        control.holdEnd = end;
        assert(control.Control(graph, &graph, end, false, false));
        for (int frame = 1; frame <= 360; ++frame)
            assert(control.Control(graph, &graph, end + frame / 120., false, false));
        assert(!control.corrections && !control.trims && graph.speed == 1.);
        assert(!graph.calls["set_time"] && !graph.calls["Evaluate"]);
        assert(control.Control(graph, &graph, end - 1., true, true));
        assert(graph.now == end - 1. && graph.calls["Evaluate"] == 1);
        assert(control.Control(graph, &graph, end - 1., false, false));
        assert(control.Control(graph, &graph, end + .5, false, false));
        assert(control.corrections == 1); // genuinely stuck before end
        graph.now = end;
        control.holdEnd = 0.; // non-Hold or unavailable duration
        assert(control.Control(graph, &graph, end + .6, false, false));
        assert(control.corrections == 2);
    }
    GakuStage::LiveMasterDrift drift;
    // all008: master remained ahead after the mixer advanced the visual target.
    assert(!drift.Observe(11.968,12.068001,12.290957,true));
    assert(drift.Observe(12.068001,12.127504,12.350462,true));
    for (int i=0;i<120;++i) {
        const double t=13.+i*.05;
        assert(!drift.Observe(t-.05,t,t+.017,true));
        assert(!drift.Observe(t-.05,t,t-.05,true));
    }
    assert(!drift.Observe(1.,1.01,1.2,true));
    assert(!drift.Observe(1.01,1.02,.9,true));
    assert(drift.Observe(1.02,1.03,.91,true));
    assert(!drift.Observe(1.03,1.04,1.2,true));
    assert(!drift.Observe(1.04,1.05,1.2,false));
    assert(!drift.Observe(1.05,1.06,1.2,true));
    assert(!drift.Observe(1.06,1.07,NAN,true));
    puts("Master clock: persistent lead/lag corrected; jitter, seek and low FPS ignored");
    using Preview=GakuStage::LivePrerender;
    using P=Preview::Phase;
    {
        // Loader owns both end callbacks. Only Stage output counters advance.
        Preview p;
        p.Begin(0);
        p.ObserveOutput(1586,14,true);
        p.Step(1,true,true,false,false,1);
        p.ObserveOutput(1586,14,true);
        assert(!p.draws);
        p.ObserveOutput(1587,15,true);
        p.ObserveOutput(1587,16,true);
        assert(p.draws==1);
        p.ObserveOutput(1588,16,true);
        assert(!p.draws);
        p.ObserveOutput(1589,17,true);
        p.ObserveOutput(1590,18,true);
        p.Step(80,true,true,false,false,1);
        assert(p.phase==P::Film);
        p.ObserveOutput(1591,19,false);
        p.ObserveOutput(1592,20,true);
        p.ObserveOutput(1593,21,true);
        p.Step(130,true,true,false,false,1);
        assert(p.phase==P::Rewind);
        p.ObserveOutput(1594,22,true);
        p.ObserveOutput(1595,23,true);
        p.Step(170,true,true,true,false,1);
        assert(p.phase==P::Ready);
    }
    for (unsigned films:{0u,1u,2u,3u,8u}) {
        Preview p;
        p.Begin(0);
        p.Step(1,false,true,true,false,films);
        assert(p.Blocks() && p.phase==P::Loading);
        p.Step(2,true,true,false,false,films);
        assert(p.phase==P::Warm);
        p.EndFrame(1); p.EndFrame(1);
        p.Step(3,true,true,false,false,films);
        assert(p.phase==P::Warm);
        p.EndFrame(2);
        p.Step(4,true,true,false,false,films);
        unsigned frame=3;
        for (unsigned n=0;n<films;++n) {
            assert(p.phase==P::Film && p.film==n && p.Blocks());
            p.EndFrame(frame++); p.EndFrame(frame++,false);
            assert(!p.draws);
            p.EndFrame(frame++); p.EndFrame(frame++);
            p.Step(5+n,true,true,false,false,films);
        }
        assert(p.phase==P::Rewind && p.Blocks());
        p.EndFrame(frame++); p.EndFrame(frame++);
        p.Step(20,true,true,false,false,films);
        assert(p.Blocks());
        p.EndFrame(frame++); p.EndFrame(frame++);
        p.Step(21,true,true,true,false,films);
        assert(!p.Blocks() && p.phase==P::Ready);
        p.Begin(30); p.Step(31,true,true,false,false);
        p.Step(10031,true,true,true,false);
        assert(p.Blocks() && p.phase==P::Failed);
        p.Begin(10032); p.Step(10033,true,true,true,true);
        assert(p.Blocks() && p.phase==P::Failed);
    }
    using Gate=GakuStage::StageStartGate;
    using A=Gate::Action;
    Gate gate;
    gate.Arm();
    assert(gate.Step(true,false,0.,10,true,false,0)==A::Wait);
    assert(gate.Step(true,true,0.,10,true,false,10)==A::Prepare);
    assert(gate.Step(true,true,0.,10,true,true,11)==A::Wait);
    assert(gate.Step(true,true,0.,11,true,false,12)==A::Wait);
    assert(gate.Step(true,true,0.,12,true,true,13)==A::Release);
    assert(gate.Step(true,true,.01,13,true,true,14)==A::Normal);
    gate.Arm();
    assert(gate.Step(true,true,4.,30,true,false,100)==A::Prepare);
    assert(gate.Step(true,true,7.,31,true,true,110)==A::Prepare);
    assert(gate.Step(true,true,7.,32,true,false,2110)==A::Failed);
    gate.Arm();
    assert(gate.Step(false,true,7.,32,true,true,2200)==A::Normal && !gate.pending);
    assert(!Gate::Matches(7.058334,7.066667) && !Gate::Matches(NAN,0.));
    using Transport = GakuStage::EngineLiveTransport;
    for (bool offline : {false,true}) {
        Transport::ClockScope clock(offline);
        for (bool movie : {false,true}) {
            Transport::ReleaseScope release(true,movie);
            assert(Transport::releasing && Transport::reuseMasterPose==(offline || !movie));
            {
                Transport::ReleaseScope running(false,movie);
                assert(!Transport::releasing && !Transport::reuseMasterPose);
            }
            assert(Transport::releasing && Transport::reuseMasterPose==(offline || !movie));
        }
        assert(!Transport::releasing && !Transport::reuseMasterPose);
    }
    for(double at : {0.,4.,7.066667,64.5}) {
        Engine actor,cam;
        GakuStage::EngineLiveTransport a,c;
        assert(a.Resolve(actor,&actor) && c.Resolve(cam,&cam));
        assert(a.Control(actor,&actor,at,true,true,true) && c.Control(cam,&cam,at,true,true));
        assert(!actor.playing && !cam.playing && actor.now==at && cam.now==at);
        {
            GakuStage::EngineLiveTransport::ReleaseScope release(true,true);
            assert(a.Control(actor,&actor,at,false,false,true) && c.Control(cam,&cam,at,false,false));
        }
        for(auto* e:{&actor,&cam})
            assert(e->playing && e->now==at && e->calls["Resume"]==1 &&
                   e->calls["Evaluate"]==1 && e->calls["set_time"]==1);
    }
    puts("Stage in-point: readiness, render barrier, seek, cancellation, timeout, coordinated release OK");
    for (double offset:{.093,.198,-.093,-.198}) for (int fps:{30,60,120}) {
        RateEngine r;
        GakuStage::EngineLiveTransport sync;
        assert(sync.Resolve(r,&r));
        sync.ResolveRate(r,&r);
        assert(sync.Control(r,&r,1,false,false));
        r.now+=offset;
        for(int i=1;i<=fps*9;++i) {
            r.now+=r.speed/fps;
            assert(sync.Control(r,&r,1.+double(i)/fps,false,false));
        }
        assert(std::abs(r.now-10.)<.011 && r.speed==1. && sync.trims);
        assert(!r.calls["Evaluate"] && !r.calls["set_time"] && r.calls["RebuildGraph"]==1);
        for(int i=1;i<=5;++i) assert(sync.Control(r,&r,10.+i*.001,false,false));
        assert(r.speed==1.);
        for(int i=1;i<=5;++i) assert(sync.Control(r,&r,10.10+i*.001,false,false));
        assert(r.speed>1.);
        assert(sync.Control(r,&r,10.105,true,false,true) && r.speed==1.);
        assert(sync.Control(r,&r,3,false,true) && r.now==3.);
    }
    puts("Audio follow: +/-93/198 ms at 30/60/120 fps, no seek, pause restore OK");
    Engine e;
    {
        Engine clock;
        GakuStage::EngineLiveTransport test;
        assert(test.Resolve(clock,&clock) && test.Control(clock,&clock,0,true,true));
        {
            GakuStage::EngineLiveTransport::ClockScope scope(true);
            assert(test.Control(clock,&clock,0,false,true) && clock.mode==1);
            auto calls=clock.calls;
            for(int i=1;i<600;++i){
                clock.now=i/60.;
                assert(test.Control(clock,&clock,clock.now,false,false));
            }
            assert(calls==clock.calls);
        }
        assert(test.Control(clock,&clock,clock.now,true,false) && clock.mode==2);
    }
    GakuStage::EngineLiveTransport t;
    assert(!t.Control(e,&e,0,false,false));
    assert(t.Resolve(e,&e));
    assert(t.Control(e,&e,126,false,false) && e.playing && e.mode==2 && e.now==126);
    const auto before=e.calls;
    for(int i=1;i<=1140;++i) {
        e.now=126+i/60.;
        assert(t.Control(e,&e,e.now,false,false));
    }
    assert(e.calls==before);
    assert(t.Control(e,&e,145,true,false) && !e.playing && e.calls["Evaluate"]==1);
    for(int i=0;i<300;++i) assert(t.Control(e,&e,145,true,false));
    assert(e.calls["Evaluate"]==1);
    assert(t.Control(e,&e,127.24,true,true) && e.now==127.24 && e.calls["Evaluate"]==2);
    assert(t.Control(e,&e,127.24,false,false) && e.playing && e.calls["Resume"]==1);
    assert(t.Control(e,&e,132.5,false,true) && e.now==132.5 && e.calls["Evaluate"]==2);
    assert(t.Control(e,&e,0,false,false) && e.now==0);
    assert(!t.Control(e,&e,NAN,true,true));
    e.playing=false;
    assert(t.Control(e,&e,0,false,true) && e.playing && e.calls["Play"]==2);
    assert(e.calls["RebuildGraph"]==2);
    t.Stopped();
    assert(t.Control(e,&e,30,true,false) && !e.playing && e.now==30);
    Engine actor;
    GakuStage::EngineLiveTransport native;
    assert(native.Resolve(actor,&actor));
    assert(native.Control(actor,&actor,34.97,false,false,true));
    actor.now=34.978405;
    assert(native.Control(actor,&actor,34.97,true,false,true));
    for(int i=0;i<300;++i) assert(native.Control(actor,&actor,34.97,true,false,true));
    assert(actor.now==34.978405 && actor.calls["Evaluate"]==0 && actor.calls["set_time"]==0);
    assert(native.Control(actor,&actor,56.85,true,true,true) && actor.calls["Evaluate"]==1);
    assert(native.Control(actor,&actor,56.85,false,false,true) && actor.playing);
    e.reject="Resume";
    assert(!t.Control(e,&e,30,false,false));
    t.Stopped();
    e.reject="Play";
    assert(!t.Control(e,&e,0,false,false) && !t.started);
    puts("EngineLiveTransport: continuous playback, pause, scrub, resume, loop, rebind and failures OK");
}

