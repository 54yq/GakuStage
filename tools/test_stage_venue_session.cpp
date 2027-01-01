#include "StageVenueSession.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <fstream>
using Session = GakuStage::StageVenueSession;
using Result = Session::Result;

struct Photo {
    int owner=1, room=2, active=2, environment=2;
    bool safe=true, removeOK=true, loadOK=true, activateOK=true;
    int removes{}, restores{};
    int refreshes{}, lastScene{};
    Session::ProbeState RefreshProbes(int scene) {
        assert(scene && scene == environment && paused);
        ++refreshes;
        lastScene = scene;
        return {272, 0, 1000, true};
    }
    bool paused{}, pauseOK=true;
    bool PauseObserver(int scene) {
        assert(!paused && scene==owner && room && active==scene);
        return paused=pauseOK;
    }
    int checks{}, resumes{};
    bool ready=true, loaderMatches=true;
    bool RestoredByOwner(int id) {return loaderMatches && id==room;}
    bool RoomReady(int id) {assert(id==room && paused); ++checks; return ready;}
    void ResumeObserver() { paused=false; ++resumes; }
    bool Safe(int o, int r) { return safe && o==owner && r==room && environment==room; }
    int Active() { return active; }
    int Room() { return room; }
    int Owner() { return owner; }
    bool Activate(int id) { if(activateOK) active=id; return activateOK; }
    bool Loaded(int id) { return id && id==room; }
    bool OnlyEnvironment(int id) { return environment==id; }
    bool Remove(int id) { assert(paused && id==2 && active==1); ++removes; return removeOK; }
    bool Reload() { assert(paused && owner==1 && !environment); ++restores; return loadOK; }
};
static void vacate(Session& s,Photo& h) {
    assert(s.Begin(h,L"env_3d_live_unit002-00-night",1,2));
    assert(s.AllowsVacancy(1) && !s.AllowsVacancy(4));
    assert(!s.Begin(h,L"env_3d_live_unit002-00-night",1,2));
    h.room=h.environment=0;
    assert(s.Removed(h));
    assert(s.phase==Session::Phase::Vacant);
}
int main(int argc,char** argv){
    for (auto name : {L"Meni Shuki Rush", L"CustomStage"}) {
        Photo h;
        Session s;
        assert(!s.Begin(h,L"Photography",1,2,true));
        assert(!s.Begin(h,L"../room",1,2,true));
        assert(s.Begin(h,name,1,2,true) && h.removes==1);
        h.room=h.environment=0;
        assert(s.Removed(h));
        h.environment=3;
        assert(s.Commit(h,3) && h.active==3);
        assert(h.refreshes==1 && h.lastScene==3);
    }
    const std::array<float,3> saved{2,.025f,-3};
    assert(!Session::RestoreObserverPosition(saved,saved));
    assert(!Session::RestoreObserverPosition(saved,{2,.0251f,-3}));
    assert(Session::RestoreObserverPosition(saved,{2,-.125069f,-3}));
    assert(Session::RestoreObserverPosition(saved,{4,.025f,-3}));
    assert(!Session::RestoreObserverPosition(saved,{2,NAN,-3}));
    assert(Session::AcceptVisibility(true,true,true,false));
    assert(!Session::AcceptVisibility(false,true,true,false));
    assert(!Session::AcceptVisibility(true,false,true,true));
    assert(Session::AcceptVisibility(false,true,false,false));
    if(argc>1) {
        std::ifstream in(argv[1]); assert(in);
        int count=0;
        for(std::string id;std::getline(in,id);){
            Session s;Photo h;
            assert(s.Begin(h,std::wstring(id.begin(),id.end()),1,2));
            h.room=h.environment=0;assert(s.Removed(h));
            h.environment=7;assert(s.Commit(h,7));
            assert(s.phase==Session::Phase::Environment);
            assert(s.BindPerformance(1,7,8,{true,true,true,true,true}));
            assert(s.phase==Session::Phase::Live);
            assert(h.refreshes==1 && h.lastScene==7 && s.probes.count==272 && s.probes.rebuilt);
            h.environment=0;assert(s.Restore(h)==Result::Wait);
            h.room=h.environment=17;assert(s.Restore(h)==Result::Done);
            assert(h.refreshes==2 && h.lastScene==17 && s.probes.count==-1);
            ++count;
        }
        assert(count>0);
        std::printf("catalog simulation: %d venues\n",count);
    }
    assert(!Session::EnvironmentName(L"env_3d_../bad"));
    assert(!Session::EnvironmentName(L"env_3d_"));
    constexpr auto room = L"env_3d_adv_danceroom-00-00-night";
    assert(Session::MatchesRoomPath(room, room));
    assert(Session::MatchesRoomPath(room, L"Assets/Scenes/env_3d_adv_danceroom-00-00-night.unity"));
    assert(Session::MatchesRoomPath(room, L"Scenes\\env_3d_adv_danceroom-00-00-night.unity"));
    assert(!Session::MatchesRoomPath(room, L"env_3d_live_unit002-00-night"));
    assert(!Session::MatchesRoomPath(room, L"env_3d_adv_danceroom-00-00-night.bundle"));
    assert(!Session::MatchesRoomPath(room, L""));
    for (unsigned mask=0;mask<32;++mask) {
        Session s;Photo h;vacate(s,h);h.environment=7;
        assert(s.Commit(h,7));
        Session::Bindings b{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};
        const bool ok=(mask&7) && ((mask&8)==0 || (mask&2)) && ((mask&16)==0 || (mask&4));
        assert(!s.BindPerformance(2,7,8,b));
        assert(!s.BindPerformance(1,3,8,b));
        assert(!s.BindPerformance(1,7,7,b));
        assert(s.BindPerformance(1,7,8,b)==ok);
        assert((s.phase==Session::Phase::Live)==ok);
    }
    {
        Photo h; Session s;
        assert(!s.Begin(h,L"other",1,2));
        assert(!s.Begin(h,L"env_3d_live_unit002-00-night",1,1));
        h.safe=false; assert(!s.Begin(h,L"env_3d_live_unit002-00-night",1,2));
        assert(!h.removes && h.active==2 && !h.paused);
        h.safe=true;h.activateOK=false;assert(!s.Begin(h,L"env_3d_live_unit002-00-night",1,2));
        h.activateOK=true;h.pauseOK=false;
        assert(!s.Begin(h,L"env_3d_live_unit002-00-night",1,2) && h.active==2 && !h.removes && !h.paused);
        h.pauseOK=true;h.removeOK=false;
        assert(!s.Begin(h,L"env_3d_live_unit002-00-night",1,2) && h.active==2 && !h.paused);
    }
    {
        Photo h; Session s;
        assert(s.Begin(h,L"env_3d_live_unit002-00-night",1,2));
        assert(!s.Removed(h) && !s.OwnsTransition() && h.active==2 && !h.paused);
    }
    for(bool commit : {false,true}){
        Photo h; Session s; vacate(s,h);
        if(commit){
            h.environment=7;
            assert(!s.Commit(h,8));
            assert(s.Commit(h,7) && h.active==7);
            h.Activate(1);h.environment=0;
        }
        assert(s.Restore(h)==Result::Wait && h.paused && h.restores==1);
        h.room=h.environment=9;
        assert(s.Restore(h)==Result::Done && h.active==9 && !h.paused);
        assert(!s.OwnsTransition() && s.Restore(h)==Result::Done && h.restores==1);
    }
    {
        Photo h; Session s; vacate(s,h);
        h.owner=10; assert(s.Restore(h)==Result::Done && !h.restores && !h.paused);
    }
    {
        Photo h; Session s; vacate(s,h);
        h.environment=13; assert(s.Restore(h)==Result::Done && !h.restores && !h.paused);
    }
    for(bool started:{false,true}){
        Photo h; Session s; vacate(s,h);
        h.loadOK=started;
        if(started)assert(s.Restore(h)==Result::Wait);
        assert(s.Restore(h)==Result::Failed && s.phase==Session::Phase::Broken && !h.paused);
        assert(s.Restore(h)==Result::Failed && h.restores==1);
    }
    for (bool changeOwner : {false,true}) {
        Photo h; Session s; vacate(s,h);
        assert(s.Restore(h)==Result::Wait);
        h.room=h.environment=42; h.ready=false;
        assert(s.Restore(h)==Result::Wait && h.paused && h.checks==1);
        assert(!h.refreshes);
        if (changeOwner) ++h.owner;
        h.ready=true;
        assert(s.Restore(h)==Result::Done && !h.paused && h.resumes==1);
        assert(h.checks==(changeOwner?1:2));
        for (int i=0;i<3600;++i) assert(s.Restore(h)==Result::Done);
        assert(h.resumes==1 && h.checks==(changeOwner?1:2));
        assert(h.refreshes==(changeOwner?0:1));
    }
    {
        Photo h; Session s; vacate(s,h);
        assert(s.Restore(h)==Result::Wait);
        h.room=h.environment=42;
        h.loaderMatches=false;
        assert(s.Restore(h)==Result::Failed);
        assert(h.restores==1 && h.checks==0 && !h.paused && h.active==1);
        assert(!h.refreshes);
    }
    std::puts("StageVenueSession OK");
}
