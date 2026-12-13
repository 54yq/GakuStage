#include "../src/StageSceneDriver.hpp"
#include <cassert>
#include <cstdio>

struct Component { bool alive=true, enabled=true; int writes=0; };
struct Bridge {
    int pins=0;
    bool canPin=true;
    void* gcTarget(void* v){return v;}
    void* gcNew(void* v,bool){if (!canPin) return nullptr; ++pins;return v;}
    void gcFree(void*){--pins;}
    template<typename T>
    T ReadValue(void*,void* object,T,void** args=nullptr){
        return args ? static_cast<Component*>(args[0])->alive : static_cast<Component*>(object)->enabled;
    }
    bool InvokeSetter(void*,void* object,void** args){
        auto* c=static_cast<Component*>(object);
        assert(c->alive);
        c->enabled=*static_cast<bool*>(args[0]);
        ++c->writes;
        return true;
    }
};
int main(){
    Bridge b;
    Component scene,other,off{true,false},destroyed;
    GakuStage::StageSceneDriver lease;
    auto hold=[&](Component* target){lease.Hold(b,target,&b,&b,&b);};
    auto release=[&]{lease.Release(b,&b,&b,&b);};
    hold(&scene);
    for(int i=0;i<10000;++i) hold(&scene);
    assert(scene.writes==1 && !scene.enabled && other.enabled && b.pins==1);
    scene.enabled=true;
    hold(&scene);
    assert(!scene.enabled && scene.writes==2);
    hold(&other);
    assert(scene.enabled && !other.enabled && b.pins==1);
    hold(nullptr);
    assert(other.enabled && !b.pins);
    hold(&off); release();
    assert(!off.enabled && off.writes==0);
    hold(&destroyed);destroyed.alive=false;release();
    assert(!b.pins && destroyed.writes==1);
    b.canPin=false; hold(&scene);
    assert(scene.enabled && !b.pins);
    puts("PASS: pause, reactivation, swap, release, disabled, destroyed, failed pin");
}
