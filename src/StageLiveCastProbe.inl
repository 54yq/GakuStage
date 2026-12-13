// Read-only, on demand on the Unity thread. No player or scene references survive a request.
static std::string SampleLiveCast(UnityIl2CppBridge& il) {
    using namespace actor_parameter_probe;
    if (!il.ready) return "null";
    auto method=[&](const char* ns,const char* name,const char* fn,int n=0)->void*{
        auto* cls=il.FindClass(ns,name);
        return cls?il.classGetMethod(cls,fn,n):nullptr;
    };
    auto visit=[&](void* cls,auto fn){
        if(!cls) return;
        bool inactive=false;
        void* args[]{il.typeGetObject(il.classGetType(cls)),&inactive};
        auto* a=args[0]?il.Invoke(il.mFindObjectsOfType,nullptr,args):nullptr;
        auto* pin=a?il.gcNew(a,true):nullptr;
        if(!pin) return;
        auto** list=reinterpret_cast<void**>(static_cast<char*>(a)+32);
        for(uintptr_t i=0,n=il.arrayLength(a);i<n;++i) if(list[i]) fn(list[i]);
        il.gcFree(pin);
    };
    auto* cam=il.Invoke(il.mCameraMain,nullptr);
    auto* tr=method("UnityEngine","Component","get_transform");
    auto* pose=cam?il.Invoke(tr,cam):nullptr;
    std::string json="{\"position\":"+ReadVector<3>(il,method("UnityEngine","Transform","get_position"),pose)
        +",\"rotation\":"+ReadVector<4>(il,method("UnityEngine","Transform","get_rotation"),pose)
        +",\"fov\":"+(cam?Number(il.ReadValue<float>(method("UnityEngine","Camera","get_fieldOfView"),cam,NAN)):"null")
        +",\"occlusion\":"+(cam && il.mCameraGetOcclusion?(il.ReadBool(il.mCameraGetOcclusion,cam)?"true":"false"):"null")
        +",\"directors\":[";
    auto* director=il.FindClass("UnityEngine.Playables","PlayableDirector");
    auto* clock=director?il.classGetMethod(director,"get_time",0):nullptr;
    auto* mode=director?il.classGetMethod(director,"get_timeUpdateMode",0):nullptr;
    visit(director,[&](void* d){
        if(json.back()!='[') json+=',';
        double t=il.ReadValue<double>(clock,d,NAN);
        json+="{\"name\":"+Text(LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,d)))+
              ",\"time\":"+(std::isfinite(t)?std::to_string(t):"null")+
              ",\"mode\":"+std::to_string(il.ReadValue<int>(mode,d,-1))+"}";
    });
    json+="],\"cast\":[";
    void* ca[]{cam};
    auto* planes=cam && il.mPlanes?il.Invoke(il.mPlanes,nullptr,ca):nullptr;
    auto* ph=planes?il.gcNew(planes,false):nullptr;
    auto* go=il.FindClass("UnityEngine","GameObject");
    auto* one=il.FindMethodWithParams(go,"GetComponentInChildren",2,"System.Type","Boolean");
    auto* many=il.FindMethodWithParams(go,"GetComponentsInChildren",2,"System.Type","Boolean");
    auto* animatorClass=il.FindClass("UnityEngine","Animator");
    auto* cull=animatorClass?il.classGetMethod(animatorClass,"get_cullingMode",0):nullptr;
    auto* update=animatorClass?il.classGetMethod(animatorClass,"get_updateMode",0):nullptr;
    auto* skinned=il.FindClass("UnityEngine","SkinnedMeshRenderer");
    auto* off=skinned?il.classGetMethod(skinned,"get_updateWhenOffscreen",0):nullptr;
    auto* anim=il.FindClass("Campus.Common","CampusActorAnimation");
    external::LiveWind swingClock;
    swingClock.BindClock(il);
    visit(il.FindClass("Campus.Common","CampusActorController"),[&](void* controller){
        auto* owner=il.Invoke(il.mComponentGetGo,controller);
        auto child=[&](void* fn,void* cls)->void*{
            if(!owner || !fn || !cls) return nullptr;
            bool inactive=false;
            void* args[]{il.typeGetObject(il.classGetType(cls)),&inactive};
            return args[0]?il.Invoke(fn,owner,args):nullptr;
        };
        auto* player=child(one,anim);
        auto* animator=child(one,animatorClass);
        if(!player || !animator) return;
        auto* renderers=child(many,skinned);
        auto* pin=renderers?il.gcNew(renderers,true):nullptr;
        unsigned total=0,inside=0,visible=0,always=0,known=0;
        if(pin){
            auto** list=reinterpret_cast<void**>(static_cast<char*>(renderers)+32);
            for(uintptr_t i=0,n=il.arrayLength(renderers);i<n;++i){
                auto* r=list[i];
                if(!r || !il.ReadBool(il.mRendererGetEnabled,r)) continue;
                ++total;
                visible+=il.ReadBool(il.mRendererIsVisible,r);
                always+=off && il.ReadBool(off,r);
                if(ph && il.mRendererBounds && il.mTestBounds){
                    auto box=il.ReadValue<std::array<float,6>>(il.mRendererBounds,r,{NAN,NAN,NAN,NAN,NAN,NAN});
                    if(!std::all_of(box.begin(),box.end(),[](float x){return std::isfinite(x);})) continue;
                    void* args[]{il.gcTarget(ph),box.data()};
                    auto* result=il.Invoke(il.mTestBounds,nullptr,args);
                    auto* value=result?static_cast<bool*>(il.objectUnbox(result)):nullptr;
                    if(value){++known;inside+=*value;}
                }
            }
            il.gcFree(pin);
        }
        if(json.back()!='[') json+=',';
        json+="{\"cullingMode\":"+std::to_string(il.ReadValue<int>(cull,animator,-1))+
            ",\"swingJobTime\":"+actor_parameter_probe::Number(StagePhotographyPlayback::InspectSwingClock(
                il,StageActorRuntime::GraphReflection().Object(player,"_animationPlayer"),swingClock))+
            ",\"updateMode\":"+std::to_string(il.ReadValue<int>(update,animator,-1))+
            ",\"enabled\":"+std::to_string(total)+",\"boundsTested\":"+std::to_string(known)+
            ",\"inFrustum\":"+std::to_string(inside)+",\"visibleAnyCamera\":"+std::to_string(visible)+
            ",\"updateOffscreen\":"+std::to_string(always)+",\"parameters\":"+ReadStageActorParameters(il,controller,player)+"}";
    });
    if(ph) il.gcFree(ph);
    return json+"]}";
}
