#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>
using ULONGLONG = unsigned long long;
static ULONGLONG tick;
static int visits, targets, profiles;
static bool active=true, lamp=true;
static ULONGLONG GetTickCount64() {return tick;}
struct PhotographyLighting {
    template<class T> static void VisitSceneComponents(auto&,void*,int scene,T visit,int other=0) {
        assert((scene==11 || scene==22) && (!other || other==22));
        ++visits;
        if(scene==11) visit(&active,nullptr);
        if(scene==22 || other==22) visit(&lamp,nullptr);
    }
};
struct UnityIl2CppBridge {
    void* gcTarget(void* p){++targets;return p;}
    void* gcNew(void* p,bool){return p;}
    void gcFree(void*){}
    template<class T> T ReadValue(void*,void*,T fallback={},void** = nullptr){
        if constexpr(std::is_arithmetic_v<T>) return T(1);
        return fallback;
    }
    void* Invoke(void*,void*,void** args=nullptr){if(!args) ++profiles;return &active;}
    void* classGetMethod(void*,const char*,int){return nullptr;}
    bool ReadBool(void*,void* p){return *static_cast<bool*>(p);}
    bool InvokeSetter(void*,void* p,void** args){*static_cast<bool*>(p)=*static_cast<bool*>(args[0]);return true;}
};
#include "NativeStageEquipment.hpp"
int main(){
    UnityIl2CppBridge il;
    GakuStage::NativeStageEquipment eq;
    auto& fog=eq.fog;
    fog.scenes={11,22};
    fog.depthFog=&active;
    fog.components=&lamp;
    fog.objectClass=[](void* p){return p;};
    fog.readField=[](void*,void* field,void* out){
        if(field==&lamp) *static_cast<void**>(out)=&active;
        else *static_cast<bool*>(out)=active;
    };
    fog.writeField=[](void*,void*,void* in){active=*static_cast<bool*>(in);};
    eq.available=1u<<eq.Local;
    eq.gates.assign(256,{&lamp,nullptr,nullptr,eq.Local});
    for(int i=0;i<120;++i){tick=i*1000/120;eq.Apply(il,eq.all,true);}
    assert(active && lamp && fog.CurrentCount()==1);
#ifdef STAGE_BASELINE
    assert(visits==4 && profiles==240 && targets==30960);
#else
    assert(visits==2 && profiles==4 && targets==4);
#endif
    std::printf("120 ticks, 256 ordinary gates, 2 volumes: scans=%d profileReads=%d targets=%d\n",visits,profiles,targets);
    eq.gates.resize(1);
    eq.Apply(il,0,true);
    assert(!active && !lamp && fog.SuppressedCount()==1);
    active=lamp=true;
    eq.Apply(il,0,true);
    assert(!active && !lamp);
    eq.Apply(il,eq.all,true);
    assert(active && lamp && !fog.SuppressedCount());
    eq.campusCartLight=0;
    eq.Apply(il,eq.all,true);
    assert(!lamp);
    eq.SetCampusCartLightEnabled(true);
    eq.Apply(il,eq.all,true);
    assert(lamp);
    eq.gates[0].checkActorRange=true;
    eq.Apply(il,eq.all,false);
    assert(!lamp);
    eq.Apply(il,eq.all,true);
    assert(lamp);
    eq.Apply(il,0,true);
    eq.Reset(il);
    assert(lamp && active && !fog.CurrentCount());
}
