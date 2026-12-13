#include "StageVenueSession.hpp"
#include <cassert>
#include <cstdio>
using Session = GakuStage::StageVenueSession;
using Result = Session::Result;

struct Photo {
    int owner=1, room=2, active=2, environment=2;
    bool safe=true, removeOK=true, loadOK=true, activateOK=true;
    int removes{}, restores{};
    bool Safe(int o, int r) { return safe && o==owner && r==room && environment==room; }
    int Active() { return active; }
    int Room() { return room; }
    int Owner() { return owner; }
    bool Activate(int id) { if(activateOK) active=id; return activateOK; }
    bool Loaded(int id) { return id && id==room; }
    bool OnlyEnvironment(int id) { return environment==id; }
    bool Remove(int id) { assert(id==2 && active==1); ++removes; return removeOK; }
    bool Reload() { assert(owner==1 && !environment); ++restores; return loadOK; }
};
static void vacate(Session& s,Photo& h) {
    assert(s.Begin(h,Session::liveName,1,2));
    assert(s.AllowsVacancy(1) && !s.AllowsVacancy(4));
    assert(!s.Begin(h,Session::liveName,1,2));
    h.room=h.environment=0;
    assert(s.Removed(h));
    assert(s.phase==Session::Phase::Vacant);
}
int main(){
    {
        Photo h; Session s;
        assert(!s.Begin(h,L"other",1,2));
        assert(!s.Begin(h,Session::liveName,1,1));
        h.safe=false; assert(!s.Begin(h,Session::liveName,1,2));
        assert(!h.removes && h.active==2);
        h.safe=true;h.activateOK=false;assert(!s.Begin(h,Session::liveName,1,2));
        h.activateOK=true;h.removeOK=false;
        assert(!s.Begin(h,Session::liveName,1,2) && h.active==2);
    }
    {
        Photo h; Session s;
        assert(s.Begin(h,Session::liveName,1,2));
        assert(s.Removed(h) && !s.OwnsTransition() && h.active==2);
    }
    for(bool commit : {false,true}){
        Photo h; Session s; vacate(s,h);
        if(commit){
            h.environment=7;
            assert(!s.Commit(h,8));
            assert(s.Commit(h,7) && h.active==7);
            h.Activate(1);h.environment=0;
        }
        assert(s.Restore(h)==Result::Wait && h.restores==1);
        h.room=h.environment=9;
        assert(s.Restore(h)==Result::Done && h.active==9);
        assert(!s.OwnsTransition() && s.Restore(h)==Result::Done && h.restores==1);
    }
    {
        Photo h; Session s; vacate(s,h);
        h.owner=10; assert(s.Restore(h)==Result::Done && !h.restores);
    }
    {
        Photo h; Session s; vacate(s,h);
        h.environment=13; assert(s.Restore(h)==Result::Done && !h.restores);
    }
    for(bool started:{false,true}){
        Photo h; Session s; vacate(s,h);
        h.loadOK=started;
        if(started)assert(s.Restore(h)==Result::Wait);
        assert(s.Restore(h)==Result::Failed && s.phase==Session::Phase::Broken);
        assert(s.Restore(h)==Result::Failed && h.restores==1);
    }
    std::puts("StageVenueSession OK");
}
