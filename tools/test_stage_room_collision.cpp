#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>

namespace {
using namespace GakuStage;
struct Object {
    int scene, layer;
    bool enabled, active;
};
Object floorObj{21,9,true,true}, unrelated{99,3,false,false};
struct Array {
    char pad[32]{};
    Object* values[2]{&floorObj,&unrelated};
} colliders;
struct Name {
    char pad[16]{};
    int length=5;
    wchar_t text[6]=L"Floor";
} floorName;
bool hasTrigger=false, isTrigger=false, missingParent=false;
int writes=0;
bool photo=false, blockMove=false;
Object partsRoot{42,12,true,true};
struct PartsName {
    char pad[16]{};
    int length{};
    wchar_t text[64]=L"mdl_env_grp_photo_danceroom-00-00(Clone)";
} partsName;
void* lookup(void*, const char* name, int) {
    std::string_view key(name);
    if (key=="SyncTransforms" || (key=="get_isTrigger" && !hasTrigger) ||
        (key=="get_parent" && missingParent)) return nullptr;
    return const_cast<char*>(name);
}
void* invoke(void* method,void* target,void** args,void**) {
    auto* obj=static_cast<Object*>(target);
    std::string_view key(static_cast<char*>(method));
    if (key=="find") return &colliders;
    if (key=="go" || key=="get_transform") return obj;
    if (key=="scene") return &obj->scene;
    if (key=="MoveGameObjectToScene") {
        assert(!target && args[0]==&partsRoot && !partsRoot.active);
        if (!blockMove) partsRoot.scene=floorObj.scene=*static_cast<int*>(args[1]);
        return nullptr;
    }
    if (key=="name" && obj==&partsRoot) return &partsName;
    if (key=="name") return &floorName;
    if (key=="get_parent" && photo && obj==&floorObj) return &partsRoot;
    if (key=="get_parent") return nullptr;
    if (key=="layer") return &obj->layer;
    if (key=="get_enabled") return &obj->enabled;
    if (key=="get_isTrigger") return &isTrigger;
    if (key=="get_activeInHierarchy" || key=="get_activeSelf") return &obj->active;
    assert(obj==&floorObj || obj==&partsRoot);
    if (key=="setLayer") obj->layer=*static_cast<int*>(args[0]);
    else if (key=="set_enabled") obj->enabled=*static_cast<bool*>(args[0]);
    else if (key=="SetActive") obj->active=*static_cast<bool*>(args[0]);
    else assert(false);
    ++writes;
    return nullptr;
}
}
int main() {
    using namespace GakuStage;
    UnityIl2CppBridge il;
    il.domainGet=[]()->void*{return &colliders;};
    il.domainGetAssemblies=[](void*,size_t* n){static void* a=&colliders; *n=1; return &a;};
    il.assemblyGetImage=il.classGetType=il.typeGetObject=il.gcTarget=il.objectUnbox=[](void* v){return v;};
    il.classFromName=[](void* v,const char*,const char*){return v;};
    il.classGetMethod=lookup;
    il.gcNew=[](void* v,bool){return v;};
    il.gcFree=[](void*){};
    il.arrayLength=[](void*)->uintptr_t{return 2;};
    il.runtimeInvoke=invoke;
    il.mFindObjectsOfType=lookup(nullptr,"find",0);
    il.mComponentGetGo=lookup(nullptr,"go",0);
    il.mGoGetScene=lookup(nullptr,"scene",0);
    il.mObjectGetName=lookup(nullptr,"name",0);
    il.mGoGetLayer=lookup(nullptr,"layer",0);
    il.mGoSetLayer=lookup(nullptr,"setLayer",1);
    LiveBundleMountRunner r;
    auto& c=r.observer.collision;
    assert(c.Visit(il,21,false,nullptr) && c.saved.size()==1 && !writes);
    floorObj={42,0,false,false};
    assert(!c.Ready(il,42,nullptr));
    assert(floorObj.layer==9 && floorObj.enabled && floorObj.active && writes==3);
    assert(c.Ready(il,42,nullptr) && writes==3);
    assert(unrelated.layer==3 && !unrelated.enabled);
    c.Clear(il);
    partsName.length=int(std::wcslen(partsName.text));
    photo=true;
    for (int i=0;i<100;++i) {
        int old=floorObj.scene;
        assert(c.Visit(il,old,false,nullptr,7));
        assert(c.parts.handle && partsRoot.scene==7 && !partsRoot.active);
        assert(!c.parts.Return(il,8,900,nullptr) && !partsRoot.active);
        int restored=i%2?old:old+1;
        assert(c.parts.Return(il,7,restored,nullptr));
        assert(partsRoot.active && partsRoot.scene==restored && !c.parts.handle);
        int count=writes;
        assert(c.parts.Return(il,7,restored,nullptr) && writes==count);
        assert(c.Visit(il,restored,true,nullptr) && writes==count);
        c.Clear(il);
    }
    blockMove=true;
    assert(!c.Visit(il,floorObj.scene,false,nullptr,7));
    assert(!c.parts.handle && partsRoot.active && partsRoot.scene==floorObj.scene);
    c.Clear(il);
    photo=false;
    floorObj.scene=42;
    hasTrigger=isTrigger=true;
    assert(c.Visit(il,42,false,nullptr) && c.saved.empty());
    c.Clear(il);
    missingParent=true;
    assert(!c.Visit(il,42,false,nullptr));
    puts("PASS stripped collider getter and SyncTransforms, room isolation, one-shot restoration, optional trigger, missing required method");
}
