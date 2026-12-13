#include "../src/StageFaceOwnership.hpp"
#include <cassert>
#include <cstdio>

using namespace GakuStage;
namespace {
struct Face { float values[6]{}; int count{6}; };
int pins{}, writes{};
struct Method { const char* name; unsigned count; };
Method methods[]{{"GetComponentInChildren",1},{"GetBlendShapeName",1},{"GetBlendShapeWeight",1},
                 {"SetBlendShapeWeight",2},{"get_blendShapeLength",0},{"get_gameObject",0}};

void MockRuntime(UnityIl2CppBridge& il) {
    auto identity = +[](void* v){return v;};
    il.domainGet = []()->void* { return methods; };
    il.domainGetAssemblies = [](void* v,size_t* n){static void* assembly=v; *n=1; return &assembly;};
    il.assemblyGetImage=il.classGetType=il.typeGetObject=il.objectUnbox=il.gcTarget=identity;
    il.classFromName=[](void* v,const char*,const char*){return v;};
    il.classGetMethod=[](void*,const char* name,int)->void*{
        for(auto& m:methods) if(!strcmp(name,m.name)) return &m;
        return nullptr;
    };
    il.classGetMethods=[](void*,void** iter)->void*{
        auto* p=*iter?static_cast<Method*>(*iter):methods;
        if(p==std::end(methods)) return nullptr;
        *iter=p+1;
        return p;
    };
    il.methodGetName=[](void* p){return static_cast<Method*>(p)->name;};
    il.methodGetParamCount=[](void* p){return static_cast<Method*>(p)->count;};
    il.methodGetParam=[](void* p,unsigned){return p;};
    il.typeGetName=[](void*){static char type[]="System.Type Int32 Single";return type;};
    il.gcNew=[](void* v,bool){++pins;return v;};
    il.gcFree=[](void*){--pins;};
    il.mComponentGetGo=&methods[5];
    il.runtimeInvoke=[](void* method,void* obj,void** args,void**)->void*{
        auto& face=*static_cast<Face*>(obj);
        if(method==&methods[0] || method==&methods[5]) return obj;
        if(method==&methods[4]) return &face.count;
        const int i=*static_cast<int*>(args[0]);
        assert(i>=0 && i<face.count);
        if(method==&methods[1]){
            static const wchar_t* names[]{L"b_eye.eye_001",L"b_brow.brow_003",L"b_iris.iris_001",
                                          L"b_mouth.mouth_001",L"under045",L"custom_Geo_Mouth_3"};
            static struct {char pad[16]; int length; wchar_t data[48];} s{};
            s.length=int(wcslen(names[i]));
            wcscpy_s(s.data,names[i]);
            return &s;
        }
        if(method==&methods[2]) return &face.values[i];
        assert(method==&methods[3]);
        face.values[i]=*static_cast<float*>(args[1]);
        ++writes;
        return nullptr;
    };
}
}
int main(){
    UnityIl2CppBridge il;
    MockRuntime(il);
    StageHeadHold api;
    api.Resolve(il);
    StageFaceOwnership guard;
    Face lead{{15,10,5,1}}, second{{1,2,3,4}};
    auto bind=[&]{guard.Prepare(il,api,0,-1,&lead,nullptr,[](int){return false;});};
    lead.count=0; bind(); assert(!guard.OwnsEyes(0,-1));
    lead.count=6; bind(); assert(guard.OwnsEyes(0,-1) && !guard.OwnsEyes(0,-2));
    guard.Prepare(il,api,1,-2,&second,nullptr,[](int i){return i==1;});
    assert(pins==2);
    lead.values[0]=0; guard.Capture(il,api,11.533333);
    lead.values[0]=90; second.values[0]=77; second.values[1]=99;
    guard.Apply(il,api,-1);
    assert(lead.values[0]==0 && second.values[0]==77 && writes==1);
    guard.Apply(il,api);
    assert(second.values[0]==1 && second.values[1]==99 && writes==2);
    lead.values[0]=100; guard.Capture(il,api,11.7);
    for(auto& v:lead.values) v=42;
    guard.Apply(il,api);
    assert(lead.values[0]==100 && lead.values[1]==10 && lead.values[2]==5 && lead.values[3]==1);
    assert(lead.values[4]==42 && lead.values[5]==42 && writes==6);
    assert(guard.Status().find("\"lastTime\":11.700000")!=std::string::npos);
    for(int i=0;i<10000;++i) guard.Apply(il,api);
    assert(writes==6);
    lead.values[0]=0; guard.Capture(il,api,11.866667);
    guard.Apply(il,api);
    assert(lead.values[0]==0);
    lead.values[2]=33;
    guard.Clear(il,api);
    assert(lead.values[0]==15 && lead.values[2]==33 && !pins && !guard.OwnsEyes(0,-1));
    puts("PASS: late scene overwrite, native blink, two actors, explicit curve, hold, custom shapes, restore");
}
