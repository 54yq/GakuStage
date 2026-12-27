#pragma once
#include "PhotographyLighting.hpp"
#include "ActorLayout.hpp"
#include <type_traits>
#include <utility>

namespace GakuStage {

// One original binder per (Photography, environment, performance) session.
// No Unity calls from the UI thread. Scene retirement waits for GetResult.
class NativeLiveBinder {
    friend struct NativeLiveBinderTest;
    friend class StageVirtualCast;
    friend struct ExamPhotoTrial;
    using IL = UnityIl2CppBridge;
    struct Api {
        void* (*fromType)(void*){};
        void* (*objectClass)(void*){};
        void* (*allocate)(void*){};
        void* (*field)(void*, const char*){};
        void* (*fieldType)(void*){};
        void* (*result)(void*){};
        bool (*assignable)(void*,void*){};
        bool (*valueType)(void*){};
        void (*setObject)(void*,void*,void*){};
        void (*set)(void*,void*,void*){};
        void (*get)(void*,void*,void*){};
        void* (*dispatch)(void*,void*){};
        bool Resolve() {
            auto module = GetModuleHandleW(L"GameAssembly.dll");
            if (!module) return false;
            auto load = [&](auto& target,const char* name) {
                target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(GetProcAddress(module,name));
                return target != nullptr;
            };
            return load(fromType,"il2cpp_class_from_type") && load(objectClass,"il2cpp_object_get_class") &&
                load(allocate,"il2cpp_object_new") && load(field,"il2cpp_class_get_field_from_name") &&
                load(fieldType,"il2cpp_field_get_type") && load(result,"il2cpp_method_get_return_type") &&
                load(assignable,"il2cpp_class_is_assignable_from") && load(valueType,"il2cpp_class_is_valuetype") &&
                load(setObject,"il2cpp_field_set_value_object") && load(set,"il2cpp_field_set_value") &&
                load(get,"il2cpp_field_get_value") && load(dispatch,"il2cpp_object_get_virtual_method");
        }
        void* ClassOfField(void* f) const { return f ? fromType(fieldType(f)) : nullptr; }
        bool Assign(void* obj,const char* name,void* value) const {
            auto* f = field(objectClass(obj),name);
            auto* type = ClassOfField(f);
            if (!type || valueType(type) || !value || !assignable(type,objectClass(value))) return false;
            setObject(obj,f,value);
            void* check{};
            get(obj,f,&check);
            return check == value;
        }
    } api;
    enum class Phase { Empty, Pending, Ready, Failed, Cancelling };
    Phase phase{};
    int owner{}, stage{}, scene{};
    void *binderPin{}, *sourcePin{}, *awaiterPin{}, *listPin{};
    void *completed{}, *finish{}, *cancel{}, *dispose{}, *listClear{}, *listAdd{}, *bindActor{};
    ULONGLONG deadline{};
    const char* reason{};
    bool published{}, optionalEnvironment{}, examTimeline{};
    static void Log(GakuLogService* log, GakuLogLevel level, const char* message) {
        if (log && log->write) log->write(log->context,level,message);
    }
    static void Drop(IL& il,void*& pin) {
        if (pin) il.gcFree(std::exchange(pin,nullptr));
    }
    static void* Unique(IL& il, void* type, int handle) {
        void* result{};
        int count{};
        PhotographyLighting::VisitSceneComponents(il,type,handle,[&](void* obj,void*) { result=obj; ++count; });
        return count==1 ? result : nullptr;
    }
    bool Fail(GakuLogService* log,const char* why) {
        reason=why;
        phase=Phase::Failed;
        Log(log,GAKU_LOG_WARNING,(std::string("[GakuStage] CampusLiveBinder: ")+why).c_str());
        return false;
    }
    void ReleaseTask(IL& il) {
        Drop(il,awaiterPin);
        if (sourcePin && dispose) il.InvokeSetter(dispose,il.gcTarget(sourcePin),nullptr);
        Drop(il,sourcePin);
    }
    bool Start(IL& il, float seconds, GakuLogService* log) {
        auto* klass=il.FindClass("Campus.Common.Live","CampusLiveBinder");
        auto* timelineType=il.FindClass("Campus.Common.Live","CampusLiveTimelineController");
        auto* envType=il.FindClass("Campus.Common.Live","CampusLiveEnvironment");
        auto* tokenType=il.FindClass("System.Threading","CancellationToken");
        auto* sourceType=il.FindClass("System.Threading","CancellationTokenSource");
        auto* taskType=il.FindClass("Cysharp.Threading.Tasks","UniTask");
        if (!klass || !timelineType || !envType || !tokenType || !sourceType || !taskType ||
            !il.methodGetParam || !api.Resolve()) return Fail(log,"缺少原生 Live 初始化接口。");
        auto* timeline=Unique(il,timelineType,scene);
        auto* environment=Unique(il,envType,stage);
        if (!timeline || (!environment && !optionalEnvironment)) return Fail(log,"无法唯一定位本次 Live 的时间轴和舞台环境。");
        auto* actorLayout=il.Invoke(il.classGetMethod(timelineType,"get_actorLayout",0),timeline);
        auto* virtuals=il.Invoke(il.classGetMethod(timelineType,"get_virtualActors",0),timeline);
        auto* ctor=il.classGetMethod(klass,".ctor",1);
        auto* paramClass=ctor ? api.fromType(il.methodGetParam(ctor,0)) : nullptr;
        auto* setup=il.FindMethodWithParams(klass,"SetupAsync",1,"CancellationToken");
        bindActor=il.FindMethodWithParams(klass,"BindActor",1,"PlayableBinding");
        if (!paramClass || paramClass!=api.ClassOfField(api.field(klass,"_param")) || api.valueType(paramClass) ||
            !setup || api.fromType(api.result(setup))!=taskType ||
            api.fromType(il.methodGetParam(setup,0))!=tokenType || !bindActor)
            return Fail(log,"CampusLiveBinder 的参数或返回类型不匹配。");
        auto* await=il.classGetMethod(taskType,"GetAwaiter",0);
        auto* awaitType=await ? api.fromType(api.result(await)) : nullptr;
        if (!awaitType || !api.valueType(taskType) || !api.valueType(awaitType))
            return Fail(log,"无法验证 UniTask 等待器。");
        completed=il.classGetMethod(awaitType,"get_IsCompleted",0);
        finish=il.classGetMethod(awaitType,"GetResult",0);
        cancel=il.classGetMethod(sourceType,"Cancel",0);
        dispose=il.classGetMethod(sourceType,"Dispose",0);
        auto* tokenOf=il.classGetMethod(sourceType,"get_Token",0);
        if (!completed || !finish || !cancel || !dispose || !tokenOf ||
            api.fromType(api.result(completed))!=il.FindClass("System","Boolean") ||
            api.fromType(api.result(finish))!=il.FindClass("System","Void"))
            return Fail(log,"原生初始化任务不支持安全等待或取消。");

        auto create=[&](void* type)->void* {
            if (!type || api.valueType(type)) return nullptr;
            auto* init=il.classGetMethod(type,".ctor",0);
            auto* obj=init ? api.allocate(type) : nullptr;
            return obj && il.InvokeSetter(init,obj,nullptr) ? obj : nullptr;
        };
        auto* params=create(paramClass);
        auto* listClass=api.ClassOfField(api.field(paramClass,"actors"));
        auto* actors=create(listClass);
        if (!params || !actors || !(listPin=il.gcNew(actors,false))) return Fail(log,"无法创建原生 Live 角色列表。");
        listClear=il.classGetMethod(listClass,"Clear",0);
        listAdd=il.classGetMethod(listClass,"Add",1);
        if (!listClear || !listAdd || api.fromType(il.methodGetParam(listAdd,0))!=il.FindClass("Campus.Common","ICampusActorController"))
            return Fail(log,"原生角色列表接口不匹配。");
        if (!api.Assign(params,"timeline",timeline) || !api.Assign(params,"campusTimeline",timeline) ||
            (environment && !api.Assign(params,"environment",environment)) || !api.Assign(params,"actors",actors) ||
            (actorLayout && !api.Assign(params,"actorLayout",actorLayout)) ||
            (virtuals && !api.Assign(params,"virtualActors",virtuals)))
            return Fail(log,"无法写入或核对原生 Live 场景引用。");
        if (examTimeline) {
            auto* playerType=il.FindClass("UnityEngine.Video","VideoPlayer");
            auto* getPlayer=il.classGetMethod(timelineType,"get_MonitorVideoPlayer",0);
            auto* player=getPlayer ? il.Invoke(getPlayer,timeline) : nullptr;
            auto* getClip=playerType && player && api.objectClass(player)==playerType
                ? il.classGetMethod(playerType,"get_clip",0) : nullptr;
            auto* clip=getClip ? il.Invoke(getClip,player) : nullptr;
            if (clip && !api.Assign(params,"monitorVideoClip",clip))
                return Fail(log,"原生考试大屏视频参数不匹配。");
            Log(log,GAKU_LOG_INFO,clip ? "[GakuStage] Exam monitor clip passed to native binder."
                                      : "[GakuStage] Exam timeline has no resolved monitor clip.");
        }
        auto* initial=api.field(paramClass,"initialTime");
        if (api.ClassOfField(initial)!=il.FindClass("System","Single")) return Fail(log,"原生 Live 时间参数无效。");
        api.set(params,initial,&seconds);
        auto* source=create(sourceType);
        if (!source || !(sourcePin=il.gcNew(source,false))) return Fail(log,"创建 Live 取消令牌失败。");
        auto* token=il.Invoke(tokenOf,source);
        auto* binder=api.allocate(klass);
        void* args[]{params};
        if (!token || api.objectClass(token)!=tokenType || !binder || !(binderPin=il.gcNew(binder,false)) ||
            !il.InvokeSetter(ctor,binder,args)) return Fail(log,"创建 CampusLiveBinder 失败。");
        void* input[]{il.objectUnbox(token)};
        auto* task=input[0] ? il.Invoke(setup,binder,input) : nullptr;
        auto* a=task && api.objectClass(task)==taskType ? il.Invoke(await,il.objectUnbox(task)) : nullptr;
        if (!a || api.objectClass(a)!=awaitType || !(awaiterPin=il.gcNew(a,true))) {
            il.InvokeSetter(cancel,source,nullptr);
            return Fail(log,"SetupAsync 未返回有效的 UniTask 等待器。");
        }
        phase=Phase::Pending;
        deadline=GetTickCount64()+30000;
        Log(log,GAKU_LOG_INFO,"[GakuStage] CampusLiveBinder.SetupAsync started.");
        return true;
    }
    void Cancel(IL& il) {
        if (phase!=Phase::Pending) return;
        phase=Phase::Cancelling;
        il.InvokeSetter(cancel,il.gcTarget(sourcePin),nullptr);
    }
    void Poll(IL& il,GakuLogService* log) {
        if (!Pending()) return;
        auto* boxed=il.gcTarget(awaiterPin);
        auto* a=boxed ? il.objectUnbox(boxed) : nullptr;
        auto* complete=a ? il.Invoke(completed,a) : nullptr;
        auto* result=complete ? static_cast<bool*>(il.objectUnbox(complete)) : nullptr;
        if (!result || !*result) {
            if (phase==Phase::Pending && (!result || GetTickCount64()>=deadline)) {
                Cancel(il);
                Log(log,GAKU_LOG_WARNING,"[GakuStage] Waiting for cancelled Live setup to drain.");
            }
            if (!result) {
                ReleaseTask(il);
                Fail(log,"无法读取 Live 初始化任务状态。");
            }
            return;
        }
        const bool cancelled=phase==Phase::Cancelling;
        // UniTask sources can be pooled. Consume GetResult exactly once,
        // including the cancellation path, then discard the boxed awaiter.
        const bool ok=il.InvokeSetter(finish,a,nullptr);
        ReleaseTask(il);
        if (!ok || cancelled) {
            Fail(log,cancelled ? "Live 初始化已取消或超时。" : "CampusLiveBinder.SetupAsync 初始化失败。");
            return;
        }
        auto* binder=il.gcTarget(binderPin);
        auto* type=api.objectClass(binder);
        auto* actors=il.Invoke(il.classGetMethod(type,"get_Actors",0),binder);
        auto* controller=il.Invoke(il.classGetMethod(type,"get_CampusTimeline",0),binder);
        auto* env=il.Invoke(il.classGetMethod(type,"get_Environment",0),binder);
        auto inScene=[&](void* obj,int expected) {
            return obj && il.ReadSceneHandle(il.Invoke(il.mComponentGetGo,obj))==expected;
        };
        if (!actors || api.objectClass(actors)!=api.objectClass(il.gcTarget(listPin)) ||
            !inScene(controller,scene) || (!(optionalEnvironment && !env) && !inScene(env,stage))) {
            Fail(log,"Live 初始化完成后场景或角色列表不匹配。");
            return;
        }
        if (actors!=il.gcTarget(listPin)) {
            Drop(il,listPin);
            listPin=il.gcNew(actors,false);
            if (!listPin) { Fail(log,"无法保留 Live 角色列表。"); return; }
        }
        phase=Phase::Ready;
        Log(log,GAKU_LOG_INFO,"[GakuStage] CampusLiveBinder.SetupAsync completed; scene references verified.");
    }
public:
    bool Pending() const {return phase==Phase::Pending || phase==Phase::Cancelling;}
    bool Ready() const {return phase==Phase::Ready;}
    const char* Error() const {return reason;}
    const char* Status() const {
        switch(phase) {
        case Phase::Empty: return "idle";
        case Phase::Pending: return "initializing";
        case Phase::Cancelling: return "cancelling";
        case Phase::Ready: return published?"ready":"binding";
        default: return "failed";
        }
    }
    template<class Attach>
    int Tick(IL& il,int photo,int environment,int timeline,float seconds,GakuLogService* log,Attach attach,bool allowMissingEnvironment = false, bool exam = false) {
        if (phase==Phase::Empty) {
            // The lesson scene has no CampusLiveEnvironment or stage equipment.
            optionalEnvironment=allowMissingEnvironment;
            examTimeline=exam;
            owner=photo; stage=environment; scene=timeline;
            if (!owner || !stage || !scene || owner==stage || stage==scene || scene==owner) {
                Fail(log,"原生 Live 的场景句柄无效。");
                return -1;
            }
            if (!Start(il,seconds,log)) return -1;
        }
        if (owner!=photo || stage!=environment || scene!=timeline) {
            Cancel(il);
            Poll(il,log);
            if (Pending()) return 2;
            Fail(log,"Live 初始化期间场景已改变。");
            return -1;
        }
        Poll(il,log);
        if (Pending()) return 2;
        if (!Ready()) return -1;
        if (!published) {
            if (!attach()) { Fail(log,"原生 Live 已初始化，但控制接口绑定失败。"); return -1; }
            published=true;
        }
        return 1;
    }
    bool Retire(IL& il,GakuLogService* log,bool shutdown=false) {
        Cancel(il);
        Poll(il,log);
        if (Pending() && !shutdown) return false;
        ReleaseTask(il);
        Drop(il,binderPin);
        Drop(il,listPin);
        *this={};
        return true;
    }

    // The console can select a sparse cast after mounting. Preserve its slot
    // indices in the very list used by CampusLiveBinder.BindActor.
    bool SetCast(IL& il,const std::array<void*,nativeActorSlots>& cast) {
        if (!Ready()) return false;
        auto* list=il.gcTarget(listPin);
        size_t count=cast.size();
        while (count && !cast[count-1]) --count;
        auto* element=api.fromType(il.methodGetParam(listAdd,0));
        if (!element || !list) return false;
        for (auto* actor : cast)
            if (actor && !api.assignable(element,api.objectClass(actor))) return false;
        if (!il.InvokeSetter(listClear,list,nullptr)) return false;
        for (size_t i=0;i<count;++i) {
            void* args[]{cast[i]};
            if (!il.InvokeSetter(listAdd,list,args)) {
                il.InvokeSetter(listClear,list,nullptr);
                return false;
            }
        }
        return true;
    }

    // Pass the original PlayableBinding (including stream name and source
    // asset) to the game. Never construct a guessed native struct layout.
    void* ActorTarget(IL& il,void* track) {
        if (!Ready() || !track) return nullptr;
        auto* enumerable=il.FindClass("System.Collections","IEnumerable");
        auto* enumerator=il.FindClass("System.Collections","IEnumerator");
        auto* disposable=il.FindClass("System","IDisposable");
        auto* output=il.FindClass("UnityEngine.Playables","PlayableBinding");
        if (!enumerable || !enumerator || !output || api.fromType(il.methodGetParam(bindActor,0))!=output) return nullptr;
        auto* outputs=il.Invoke(il.classGetMethod(api.objectClass(track),"get_outputs",0),track);
        auto method=[&](void* obj,void* iface,const char* name)->void* {
            if (!obj || !iface || !api.assignable(iface,api.objectClass(obj))) return nullptr;
            auto* m=il.classGetMethod(iface,name,0);
            return m ? api.dispatch(obj,m) : nullptr;
        };
        auto* get=method(outputs,enumerable,"GetEnumerator");
        auto* iter=get ? il.Invoke(get,outputs) : nullptr;
        auto* pin=iter ? il.gcNew(iter,true) : nullptr;
        if (!pin) return nullptr;
        auto* move=method(iter,enumerator,"MoveNext");
        auto* current=method(iter,enumerator,"get_Current");
        auto* close=method(iter,disposable,"Dispose");
        void* target=nullptr;
        auto* self=api.valueType(api.objectClass(iter)) ? il.objectUnbox(iter) : iter;
        if (move && current && il.ReadBool(move,self)) {
            auto* binding=il.Invoke(current,self);
            if (binding && api.objectClass(binding)==output && api.valueType(output)) {
                void* args[]{il.objectUnbox(binding)};
                target=il.Invoke(bindActor,il.gcTarget(binderPin),args);
            }
        }
        if (close) il.InvokeSetter(close,self,nullptr);
        Drop(il,pin);
        return target;
    }
};
} // namespace GakuStage

