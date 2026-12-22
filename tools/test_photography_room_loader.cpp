#include "../src/GakuStagePlugin.cpp"
#include <cassert>
#include <cstdio>
using namespace GakuStage;
namespace {
int manager, loader, scene=-115242, owner=-54798, task, awaiter, token;
int sceneType, loaderType, awaiterType, taskType, currentField, managerField;
int enumerate, getGo, getScene, getName, none, reload, getAwaiter, completed, finish;
int starts, finishes;
bool ready, error;
struct List { char header[32]; void* item; } list{{},&manager};
struct Name { char header[16]; int length; wchar_t data[64]; } nameValue{{},0,L"env_3d_adv_danceroom-00-00-noon"};
void* Link(void* value){return value;}
void* Invoke(void* method,void* obj,void** args,void** exc){
    if(method==&enumerate)return &list;
    if(method==&getGo)return obj;
    if(method==&getScene)return &owner;
    if(method==&getName)return &nameValue;
    if(method==&none)return &token;
    if(method==&reload){
        assert(obj==&loader && args[0]==&token);
        ++starts;
        return &task;
    }
    if(method==&getAwaiter)return &awaiter;
    if(method==&completed)return &ready;
    assert(method==&finish && obj==&awaiter);
    ++finishes;
    if(error)*exc=&error;
    return nullptr;
}
}
int main(){
    UnityIl2CppBridge il;
    il.gcNew=[](void* o,bool){return o;};
    il.gcTarget=il.objectUnbox=il.typeGetObject=il.classGetType=Link;
    il.gcFree=[](void*){};
    il.arrayLength=[](void*)->uintptr_t{return 1;};
    il.mFindObjectsOfType=&enumerate;il.mComponentGetGo=&getGo;il.mGoGetScene=&getScene;
    il.runtimeInvoke=Invoke;
    LiveBundleMountRunner::PhotographyRoomLoader a;
    a.managerType=&manager;a.loaderPin=&loader;a.sceneType=&sceneType;a.loaderType=&loaderType;
    a.loaderField=&managerField;a.sceneField=&currentField;
    a.awaiterType=&awaiterType;a.taskType=&taskType;
    a.sceneName=&getName;a.reload=&reload;a.none=&none;
    a.completed=&completed;a.finish=&finish;a.getAwaiter=&getAwaiter;
    a.box=[](void* field,void*)->void*{return field==&currentField?&scene:&loader;};
    a.objectClass=[](void* o)->void*{
        if(o==&loader)return &loaderType;
        if(o==&scene)return &sceneType;
        if(o==&task)return &taskType;
        return &awaiterType;
    };
    nameValue.length=int(wcslen(nameValue.data));
    const int old=scene;
    assert(!a.Start(il,owner+1,old,nameValue.data));
    assert(!a.Start(il,owner,old,L"env_3d_adv_other"));
    scene=-122190;
    assert(!a.Start(il,owner,old,nameValue.data) && !starts);
    scene=old;
    assert(a.Start(il,owner,old,nameValue.data));
    assert(!a.Start(il,owner,old,nameValue.data) && starts==1);
    assert(a.Pending(il) && !finishes);
    ready=true;scene=-122190;
    assert(!a.Pending(il) && !a.failed && a.Current(il,&loader)==scene);
    assert(!a.Pending(il) && finishes==1);
    error=true;
    assert(a.Start(il,owner,scene,nameValue.data));
    assert(!a.Pending(il) && a.failed && finishes==2);
    a.Release(il);
    assert(!a.loaderPin && !a.awaiterPin);
    puts("Photography loader mock OK");
}
