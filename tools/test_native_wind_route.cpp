#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>
using namespace GakuStage;
using W=external::LiveWind;
struct Actor { int id; void* animation; };
struct Manager {float weight=42; W::Sample wind{};};
static bool alive=true, active=true, reject=false;
static float powerX,axisX=1,zero;
static int late,source, setter, field, cls, enabled, calls=0, refresh, refreshes=0;
static void* invoke(void* m,void* obj,void** args,void** exc) {
    if(m==&late) return nullptr;
    if(m==&refresh){assert(args[0]==obj);++refreshes;return nullptr;}
    if(m==&alive) return &alive;
    if(m==&enabled) return &active;
    assert(m==&setter);
    ++calls;
    if (reject) {*exc=&reject;return nullptr;}
    Manager snapshot{};
    std::memcpy(&snapshot,args[0],sizeof(snapshot));
    auto& current=*static_cast<Manager*>(obj);
    assert(current.weight==snapshot.weight);
    current.wind=snapshot.wind;
    return nullptr;
}
namespace GakuStage::external {
struct NativeWindRouteTest {
static void Run(){
    UnityIl2CppBridge il;
    il.runtimeInvoke=invoke;
    il.gcNew=[](void* p,bool){return p;};
    il.gcFree=[](void*){};
    il.gcTarget=il.objectUnbox=[](void* p){return p;};
    W w;
    w.enabled=true;
    w.sources.push_back({&source,0});
    w.active=&enabled;
    w.lateUpdate=&late;
    w.weight=&axisX;
    w.priority=w.typeField=&zero;
    w.channels.fill(&zero);
    w.channels[11]=&powerX;
    w.nativeSetter=&setter;
    w.layout.alive=&alive;
    w.layout.property=&field;
    w.layout.managerClass=&cls;
    w.layout.start=offsetof(Manager,wind);
    auto& r=w.layout.reflect;
    r.objectClass=[](void*)->void*{return &cls;};
    r.getField=[](void*,const char* s)->void*{return const_cast<char*>(s);};
    r.fieldType=[](void* f){return f;};
    r.typeCode=[](void* f){return std::strcmp(static_cast<char*>(f),"m_Value")==0?0x0c:0x12;};
    r.readField=[](void* o,void* f,void* v){
        if (f==&field) std::memcpy(v,o,sizeof(Manager));
        else if(f==&zero || f==&axisX || f==&powerX) std::memcpy(v,f,sizeof(float));
        else if (std::strcmp(static_cast<char*>(f),"m_Value")==0) std::memcpy(v,o,sizeof(float));
        else if (std::strncmp(static_cast<char*>(f),"direction",9)==0) *static_cast<void**>(v)=static_cast<char*>(f)[9]=='X'?&axisX:&zero;
        else *static_cast<void**>(v)=o;
    };
    Manager a,b,c;
    std::array<Actor,3> actors{{{7,&a},{31,&b},{22,&c}}};
    auto play=[&](std::array<int,3> cast,float power){
        powerX=power;
        active=power>0;
        w.Apply(il,actors,cast);
        assert(w.frameValid);
        assert(w.frame[0]==power && w.activeSources==(power>0?1:0));
        w.SubmitNative(il);
    };
    powerX=.75f;
    active=true;
    w.settings.wind=2;w.settings.percent=200;
    assert(w.SampleFrame(il,0.0)&&w.frame[0]==1.5f&&w.frame[3]==1);
    w.settings.wind=1;
    assert(w.SampleFrame(il,0.0)&&w.frame==W::Sample{});
    w.settings={};
    w.actorWind.follow={true,false,true};
    play({31,22,7},.6f);
    assert(a.wind[0]==.6f && b.wind[0]==.6f && c.wind[0]==0 && w.linked==3 && w.nativeApplied==7);
    play({31,22,7},.6f);assert(calls==2);
    play({22,31,7},.7f);
    assert(a.wind[0]==.7f && b.wind[0]==0 && c.wind[0]==.7f);
    play({0,7,22},.5f);
    assert(a.wind[0]==0 && b.wind[0]==0 && c.wind[0]==.5f && w.nativeApplied==6 && w.linked==2);
    actors[0].animation=&c;
    play({0,7,22},.9f);
    assert(w.managers==1 && w.nativeShared==1 && w.nativeApplied==4 && c.wind[0]==.9f);
    c.weight=14;
    w.Clear(il);
    assert(!c.wind[0] && c.weight==14 && !w.nativeApplied);
    play({22,0,0},.3f);
    c.wind[0]=.2f;
    w.Clear(il);
    assert(c.wind[0]==.2f);
    reject=true;play({22,0,0},.7f);
    assert(w.nativeRejected==1 && !w.nativeApplied);
    reject=false;play({22,0,0},0);
    assert(!c.wind[0]);
    w.Clear(il);
    assert(c.wind[0]==.2f);
    struct Peer {int id; void* animation; bool actorsAdded;};
    void *first=&a,*second=&a,*added=nullptr;
    std::array<Peer,3> peers{{{1,&first,false},{2,&second,false},{3,&added,true}}};
    r.readField=[](void* obj,void* f,void* v){
        auto name=static_cast<const char*>(f);
        *static_cast<void**>(v)=std::strcmp(name,"manageData")==0 ? *static_cast<void**>(obj) : obj;
    };
    w.setReference=[](void* rig,void*,void* m){*static_cast<void**>(rig)=m;};
    il.classGetMethod=[](void*,const char* name,int count)->void*{
        assert(count==1 && !std::strcmp(name,"UpdateManageProperty"));
        return &refresh;
    };
    auto connect=[&](std::array<int,3> ids){w.ConnectImported(il,peers,ids);};
    connect({0,3,0});
    assert(added==&a && w.borrowedMask==2);
    connect({0,3,0});
    assert(refreshes==1 && w.refreshedMask==2);
    connect({3,0,0});
    assert(added==&a && w.borrowedMask==1);
    assert(refreshes==3 && w.refreshedMask==1);
    added=&b;
    connect({3,0,0});
    assert(added==&b && !w.borrowedMask);
    assert(refreshes==3 && !w.refreshedMask);
    added=nullptr;
    second=&b;
    connect({3,0,0});
    assert(!added && w.missingManagerMask==1);
    second=nullptr;
    connect({3,0,0});
    assert(!added);
    second=&a;
    peers[2].animation=nullptr;
    connect({3,0,0});
    assert(w.missingRigMask==1);
    peers[2].animation=&added;
    connect({3,0,0});
    assert(added==&a);
    connect({1,0,0});
    assert(!added);
    connect({3,0,0});
    w.Release(il);
    assert(!added && !w.borrowedMask);
    assert(refreshes==7 && !w.refreshedMask);
    puts("Native wind: reordering, sparse cast, switches, shared manager, calm, rejection, release OK");
}
};
}
int main(){GakuStage::external::NativeWindRouteTest::Run();}

