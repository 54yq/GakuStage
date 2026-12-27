// Offline regression for StageMonitorLinks. Use the same class with a fake Unity bridge.
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#include <cstdio>
namespace GakuStage {
constexpr size_t nativeActorSlots=3;
struct Node{
    std::wstring name;
    Node *parent{},*actor{},*constraint{},*source{},*look{},*follow{},*bound{};
    std::array<float,3> pos{},offset{};
    bool active=false;
    float weight=1;
};
static int32_t ValueSize(void*,uint32_t* a){*a=8;return 16;}
static void* GetModuleHandleW(const wchar_t*) {return (void*)1;}
static auto GetProcAddress(void*,const char*){return &ValueSize;}
struct UnityIl2CppBridge {
    void *mComponentGetGo=(void*)"go",*mObjectGetName=(void*)"name";
    int pins{};
    void* gcNew(void* obj,bool){++pins;return obj;}
    void gcFree(void*){--pins;}
    void* gcTarget(void* obj){return obj;}
    void* FindClass(const char*,const char* name){return (void*)name;}
    void* classGetMethod(void*,const char* name,int){return (void*)name;}
    void* FindMethodWithParams(void*,const char* name,int,const char*){return (void*)name;}
    void* typeGetObject(void* v){return v;}
    void* classGetType(void* v){return v;}
    int ReadSceneHandle(void*){return 7;}
    void* Invoke(void* m,void* o,void** args=nullptr){
        auto& n=*(Node*)o;
        std::string key=(char*)m;
        if(key=="get_parent")return n.parent;
        if(key=="get_ActorController")return n.bound;
        if(key=="GetComponent")return !strcmp((char*)args[0],"PositionConstraint")?n.constraint:n.actor;
        return o;
    }
    bool ReadBool(void* m,void* o){return strcmp((char*)m,"get_activeSelf")!=0 || ((Node*)o)->active;}
    template<class T>T ReadValue(void* m,void* o,T,void** =nullptr){
        auto& n=*(Node*)o;
        std::string key=(char*)m;
        if constexpr(std::is_same_v<T,int>)return key=="get_translationAxis"?7:1;
        else if constexpr(std::is_same_v<T,float>)return n.weight;
        else if constexpr(std::is_same_v<T,std::array<float,3>>)return key=="get_position"?n.pos:n.offset;
        else return {n.source,1.f};
    }
    bool InvokeSetter(void* m,void* o,void** args){
        auto& n=*(Node*)o;
        std::string key=(char*)m;
        if(key=="SetActorController")n.bound=(Node*)args[0];
        else if(key=="SetActive")n.active=*(bool*)args[0];
        else if(key=="set_position")std::memcpy(n.pos.data(),args[0],12);
        else assert(false);
        return true;
    }
};
struct LiveBundleMountRunner{static std::wstring ReadString(void* p){return ((Node*)p)->name;}};
namespace actor_parameter_probe {
struct Reflection{
    void* Object(void* o,const char* key)const{
        auto& n=*(Node*)o;
        return !strcmp(key,"m_Follow")?n.follow:!strcmp(key,"m_LookAt")?n.look:n.actor;
    }
};
}
}
#include "monitor_links_under_test.hpp"
int main(){
    using namespace GakuStage;
    UnityIl2CppBridge il;
    StageMonitorLinks links;
    links.Resolve(il,7);
    Node root{L"VirtualActor_00"},head{L"Head"},hc,cam[4],constraint[4],image,a,b;
    root.actor=&root;head.parent=&root;head.constraint=&hc;hc.offset[1]=.2f;
    for(int i=0;i<4;i++){
        cam[i].constraint=&constraint[i];constraint[i].source=&head;
        constraint[i].offset={float(i),-.270523f,-.768821f};
        links.Discover(il,&image,&cam[i],{});
    }
    links.Bind(il,[&](size_t s){assert(!s);return &a;});
    assert(root.active && root.bound==&a);
    for(float x:{1.f,2.f,2.f,-5.f}){
        links.Sync(il,[&](size_t){return std::array<float,3>{x,6.f,10.f};});
        for(int i=0;i<4;i++)assert(cam[i].pos[0]==x+i && std::abs(cam[i].pos[1]-5.929477f)<.0001f);
    }
    assert(links.Status()==R"({"indirectImages":4,"actors":1,"syncedCameras":4})");
    constraint[0].weight=.5f;
    links.Sync(il,[&](size_t){return std::array<float,3>{0,0,0};});
    assert(cam[0].pos[0]==-5.f);
    links.Bind(il,[&](size_t){return &b;});
    assert(root.bound==&b);
    cam[2].pos[0]=101.f;
    links.Clear(il);
    assert(!il.pins && !root.bound && !root.active && cam[0].pos[0]==0);
    assert(cam[2].pos[0]==101.f);
    links.Resolve(il,7);
    root.active=true;root.bound=&b;
    Node look,primary;
    look.look=&head;
    links.Discover(il,&image,&look,{});
    primary.actor=&root;
    links.Discover(il,&primary,&look,{});
    links.Bind(il,[&](size_t){return &a;});
    assert(root.bound==&a && il.pins==2);
    links.Clear(il);
    assert(root.active && root.bound==&b && !il.pins);
    links.Resolve(il,7);
    links.Discover(il,&primary,&look,{});
    links.DelegateTo(il,[&](void* actor){return actor==&root;});
    links.Bind(il,[&](size_t){return &a;});
    assert(root.bound==&b);
    root.bound=&a;
    links.Bind(il,[&](size_t){return &a;});
    links.Clear(il);
    assert(root.active && root.bound==&a && !il.pins);
    puts("PASS: 4 sources / seek / paused / mixed weight / recast / release / LookAt / direct deduplication");
}
