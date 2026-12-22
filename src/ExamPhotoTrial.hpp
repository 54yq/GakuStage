#pragma once
#include "NativeLiveBinder.hpp"

namespace GakuStage {
// Test build only. Never activate the manager's GameObject: Awake registers a
// global singleton. Only invoke its explicit resource-name selectors.
struct ExamPhotoTrial {
    using IL=UnityIl2CppBridge;
    NativeLiveBinder::Api api;
    void *owner{}, *music{}, *source{}, *awaiter{}, *destroy{}, *dispose{}, *cancel{}, *done{}, *finish{};
    bool attempted{}, cancelling{}, checkedActor{};
    ULONGLONG actorDue{}, actorUntil{};
    int scene{};
    ULONGLONG deadline{};
    static void Write(GakuLogService& log,const std::string& s) {
        log.write(log.context,GAKU_LOG_INFO,("[GakuStage] exam trial "+s).c_str());
    }
    void Release(IL& il) {
        if (source && dispose) il.InvokeSetter(dispose,il.gcTarget(source),nullptr);
        if (owner) { void* a[]{il.gcTarget(owner)}; if(a[0]) il.Invoke(destroy,nullptr,a); }
        for (auto p:{&owner,&music,&source,&awaiter}) if (*p) { il.gcFree(*p); *p=nullptr; }
    }
    std::string Text(IL& il,void* obj,const char* field) {
        if (!obj) return "?";
        auto* f=api.field(api.objectClass(obj),field);
        if (!f || api.ClassOfField(f)!=il.FindClass("System","String")) return "?";
        void* value{}; api.get(obj,f,&value);
        if (!value) return "null";
        auto s=LiveBundleMountRunner::ReadString(value);
        std::string out;
        for (auto c:s) out+=c>=33 && c<=126 ? static_cast<char>(c) : '_';
        return out;
    }
    // Convert the selected photography costume with the game's own overload.
    // No card identifier is inferred from a costume or written to a save.
    void* ActorInfo(IL& il,int photo,int slot) {
        auto* presenter=il.FindClass("Campus.Photography","Photography3DPresenter");
        auto* wrapper=il.FindClass("Campus.Photography","PhotographyActor");
        auto* utility=il.FindClass("Campus.Common","CampusActorUtility");
        auto* desc=il.FindClass("Campus.Common","CampusActorDescriptor");
        auto* info=il.FindClass("Campus.InGame.Exam","Exam3DActorInfo");
        auto* str=il.FindClass("System","String");
        if (!presenter || !wrapper || !utility || !desc || !info || !str) return nullptr;
        auto* view=NativeLiveBinder::Unique(il,presenter,photo);
        auto* at=il.classGetMethod(presenter,"GetPhotographyActor",1);
        if (!view || !at || api.fromType(il.methodGetParam(at,0))!=il.FindClass("System","Int32")) return nullptr;
        void* a[]{&slot};
        auto* actor=il.Invoke(at,view,a);
        if (!actor || api.objectClass(actor)!=wrapper) return nullptr;
        auto get=[&](void* obj,const char* getter)->void* {
            if (!obj) return nullptr;
            return il.Invoke(il.classGetMethod(api.objectClass(obj),getter,0),obj);
        };
        auto* controller=get(actor,"get_Actor");
        if (!controller || il.ReadSceneHandle(il.Invoke(il.mComponentGetGo,controller))!=photo) return nullptr;
        auto* data=get(actor,"get_IdolSlot");
        auto* body=get(data,"get_BodyCostume");
        auto* head=get(data,"get_HeadCostume");
        auto* id=get(actor,"get_CharacterId");
        if (!body || !head || !id || api.objectClass(id)!=str) return nullptr;
        void* it{}; void* factory{};
        while(auto* m=il.classGetMethods(utility,&it)) {
            auto* name=il.methodGetName(m);
            if (!name || std::string_view(name)!="CreateActorDescriptor" || il.methodGetParamCount(m)!=3 ||
                api.fromType(api.result(m))!=desc) continue;
            auto* b=api.fromType(il.methodGetParam(m,0));
            auto* h=api.fromType(il.methodGetParam(m,1));
            auto* props=api.fromType(il.methodGetParam(m,2));
            if (!b || !h || !props || api.valueType(props) || !api.assignable(b,api.objectClass(body)) ||
                !api.assignable(h,api.objectClass(head))) continue;
            if (factory) return nullptr;
            factory=m;
        }
        if (!factory) return nullptr;
        void* costume[]{body,head,nullptr};
        auto* descriptor=il.Invoke(factory,nullptr,costume);
        if (!descriptor || api.objectClass(descriptor)!=desc) return nullptr;
        auto* ctor=il.FindMethodWithParams(info,".ctor",2,"System.String","System.String");
        auto* set=il.classGetMethod(info,"SetDescriptor",1);
        if (!ctor || !set || api.fromType(il.methodGetParam(set,0))!=desc) return nullptr;
        auto* result=api.allocate(info);
        void* empty=il.stringNew("");
        void* params[]{empty,empty}; void* bind[]{descriptor};
        if (!result || !empty || !il.InvokeSetter(ctor,result,params) ||
            !il.InvokeSetter(set,result,bind) || get(result,"get_Descriptor")!=descriptor) return nullptr;
        auto* actual=get(result,"get_ActorCharacterId");
        if (!actual || api.objectClass(actual)!=str || LiveBundleMountRunner::ReadString(id).empty() ||
            LiveBundleMountRunner::ReadString(id)!=LiveBundleMountRunner::ReadString(actual)) return nullptr;
        return result;
    }
    void Select(IL& il,void* manager,GakuLogService& log) {
        auto mod=GetModuleHandleW(L"GameAssembly.dll");
        auto literal=reinterpret_cast<void(*)(void*,void*)>(GetProcAddress(mod,"il2cpp_field_static_get_value"));
        auto base=reinterpret_cast<void*(*)(void*)>(GetProcAddress(mod,"il2cpp_class_enum_basetype"));
        auto flags=reinterpret_cast<int(*)(void*)>(GetProcAddress(mod,"il2cpp_field_get_flags"));
        auto isEnum=reinterpret_cast<bool(*)(void*)>(GetProcAddress(mod,"il2cpp_class_is_enum"));
        if (!literal || !base || !flags || !isEnum) return;
        auto* cls=api.objectClass(manager);
        auto* env=il.classGetMethod(cls,"GetAuditionEnvironmentAssetName",3);
        auto* tln=il.classGetMethod(cls,"GetTimelineAssetNames",4);
        if (!env || !tln) return;
        auto param=[&](void* m,int i){return api.fromType(il.methodGetParam(m,i));};
        for(int i=0;i<3;i++) if(param(env,i)!=param(tln,i==2?3:i)) return;
        auto decode=[&](int i,const char* name,int& out){
            auto* type=param(tln,i);
            if (!type || !isEnum(type) || api.fromType(base(type))!=il.FindClass("System","Int32")) return false;
            auto* f=api.field(type,name);
            if (!f || (flags(f)&0x50)!=0x50 || api.ClassOfField(f)!=type) return false;
            literal(f,&out); return true;
        };
        for(auto mode:{"NextIdolAudition","HatsuboshiIdolFestival","FirstStar"}) {
            for(auto step:{"AuditionMid1","AuditionMid2","AuditionFinal"}) {
              for(auto group:{"Unknown","Selection","Final"}) {
                if(std::string_view(step)!="AuditionFinal" && std::string_view(group)!="Selection") continue;
                int p{},s{},split{},phase{};
                if (!decode(0,mode,p) || !decode(1,step,s) ||
                    !decode(2,group,split) ||
                    !decode(3,"Exam",phase)) { Write(log,"enum mismatch"); return; }
                void* e[]{&p,&s,&phase}; void* t[]{&p,&s,&split,&phase};
                auto tuple=[&](void* method,void** args){
                    auto* result=il.Invoke(method,manager,args);
                    return Text(il,result,"Item1")+","+Text(il,result,"Item2");
                };
                Write(log,std::string(mode)+" "+step+" "+group+" env="+tuple(env,e)+" timeline="+tuple(tln,t));
              }
            }
        }
    }
    bool Start(IL& il,GakuLogService& log) {
        if (!api.Resolve() || !il.methodGetParam) return false;
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* obj=il.FindClass("UnityEngine","Object");
        auto* mgr=il.FindClass("Campus.InGame","AuditionBattle3DManager");
        auto* audio=il.FindClass("Campus.InGame.Exam","ExamBgmController");
        auto* cts=il.FindClass("System.Threading","CancellationTokenSource");
        auto* taskType=il.FindClass("Cysharp.Threading.Tasks","UniTask");
        auto* token=il.FindClass("System.Threading","CancellationToken");
        auto* boolean=il.FindClass("System","Boolean");
        if(!go || !obj || !mgr || !audio || !cts || !taskType || !token || !boolean) return false;
        if (!il.mFindObjectsOfType) return false;
        for(auto* cls:{mgr,audio}) {
            bool inactive=true;
            void* search[]{il.typeGetObject(il.classGetType(cls)),&inactive};
            auto* existing=search[0]?il.Invoke(il.mFindObjectsOfType,nullptr,search):nullptr;
            if (!existing || il.arrayLength(existing)) {
                Write(log,"existing controller or unknown ownership; skipped");
                return false;
            }
        }
        auto* ctor=il.FindMethodWithParams(go,".ctor",1,"String");
        auto* add=il.FindMethodWithParams(go,"AddComponent",1,"System.Type");
        auto* active=il.classGetMethod(go,"SetActive",1);
        destroy=il.FindMethodWithParams(obj,"Destroy",1,"UnityEngine.Object");
        auto* init=il.classGetMethod(audio,"InitializeAsync",2);
        auto* await=il.classGetMethod(taskType,"GetAwaiter",0);
        auto* at=await?api.fromType(api.result(await)):nullptr;
        if(!ctor || !add || !active || !destroy || !init || !at || !api.valueType(at) ||
           api.fromType(api.result(init))!=taskType || api.fromType(il.methodGetParam(init,0))!=boolean ||
           api.fromType(il.methodGetParam(init,1))!=token) return false;
        done=il.classGetMethod(at,"get_IsCompleted",0);
        finish=il.classGetMethod(at,"GetResult",0);
        dispose=il.classGetMethod(cts,"Dispose",0);
        cancel=il.classGetMethod(cts,"Cancel",0);
        auto* ct=il.classGetMethod(cts,"get_Token",0);
        auto* cc=il.classGetMethod(cts,".ctor",0);
        if(!done || !finish || !dispose || !cancel || !ct || !cc ||
           api.fromType(api.result(done))!=boolean || api.fromType(api.result(finish))!=il.FindClass("System","Void")) return false;
        auto* target=api.allocate(go);
        void* name[]{il.stringNew("GakuStage Exam Photo Trial")};
        if (!target || !name[0] || !il.InvokeSetter(ctor,target,name)) return false;
        owner=il.gcNew(target,false);
        if (!owner) { void* a[]{target}; il.Invoke(destroy,nullptr,a); return false; }
        bool off=false; void* arg[]{&off};
        if (!il.InvokeSetter(active,target,arg) || il.ReadValue<bool>(il.classGetMethod(go,"get_activeSelf",0),target,true)) return false;
        auto attach=[&](void* cls){
            void* type[]{il.typeGetObject(il.classGetType(cls))};
            return type[0]?il.Invoke(add,target,type):nullptr;
        };
        auto* manager=attach(mgr);
        if (manager && api.objectClass(manager)==mgr) Select(il,manager,log);
        else Write(log,"inactive manager unavailable");
        auto* controller=attach(audio);
        if (!controller || api.objectClass(controller)!=audio || !(music=il.gcNew(controller,false))) return false;
        auto* request=api.allocate(cts);
        if(!request || !il.InvokeSetter(cc,request,nullptr) || !(source=il.gcNew(request,false))) return false;
        auto* boxed=il.Invoke(ct,request);
        if (!boxed || api.objectClass(boxed)!=token) return false;
        void* args[]{&off,il.objectUnbox(boxed)};
        auto* task=il.Invoke(init,controller,args);
        auto* a=task && api.objectClass(task)==taskType?il.Invoke(await,il.objectUnbox(task)):nullptr;
        if(!a || api.objectClass(a)!=at || !(awaiter=il.gcNew(a,true))) {
            il.InvokeSetter(cancel,request,nullptr); return false;
        }
        deadline=GetTickCount64()+15000;
        return true;
    }
    void Tick(IL& il,GakuLogService& log,int photo) {
        if (!attempted && photo) {
            attempted=true; scene=photo;
            Write(log,"photography only, no playback");
            if(!Start(il,log)) { Write(log,"initialization unavailable"); Release(il); }
        }
        if (!checkedActor && photo && photo==scene && GetTickCount64()>=actorDue) {
            const auto now=GetTickCount64();
            if (!actorUntil) actorUntil=now+15000;
            actorDue=now+1500;
            if (!il.classGetMethods || !il.methodGetName || !il.methodGetParam ||
                !il.methodGetParamCount || !api.Resolve()) checkedActor=true;
            else if (ActorInfo(il,photo,0)) {
                checkedActor=true;
                Write(log,"photography slot 0 descriptor and Exam3DActorInfo character match");
            } else if (now>=actorUntil) {
                checkedActor=true;
                Write(log,"slot 0 descriptor unavailable or character mismatch");
            }
        }
        if(!awaiter) return;
        auto* a=il.objectUnbox(il.gcTarget(awaiter));
        if(!il.ReadValue<bool>(done,a,false)) {
            if(!cancelling && (photo!=scene || GetTickCount64()>=deadline)) {
                cancelling=true; il.InvokeSetter(cancel,il.gcTarget(source),nullptr);
                Write(log,"cancelling");
            }
            return;
        }
        bool ok=il.InvokeSetter(finish,a,nullptr);
        auto* bgm=il.gcTarget(music);
        Write(log,std::string("BGM ")+(cancelling?"cancelled":ok?"initialized":"failed")+
            " first="+Text(il,bgm,"_firstHalfAssetName")+" last="+Text(il,bgm,"_lastHalfAssetName"));
        Release(il);
    }
};
}
