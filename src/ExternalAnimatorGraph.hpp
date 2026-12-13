#pragma once
#include "StageActorRuntime.hpp"

namespace GakuStage::external {
// Feed the stock Campus physics job with scene-space constraints. Use Unity
// jobs and managed APIs only. A masked scene sync will retain the photo pose.
class AnimatorGraph {
    using IL=UnityIl2CppBridge;
    struct Handle { void* ptr{}; unsigned version{}; bool operator==(const Handle&) const=default; };
    Handle graph{},root{};
    struct Link { Handle node{}; void* job{}; };
    std::vector<Link> links;
    void *valid{},*nodeValid{},*setMode{},*getMode{},*evaluate{},*destroy{},*getInput{},*setCount{},*disconnect{};
    void *component{},*destroyObject{},*binder{},*releaseJob{};
    int manualMode{-1},originalMode{-1},originalInputs{-1};
    bool attached{},manual{},resized{};
    float last{-1};
    const char* state="idle";
    unsigned steps{}, roots{}, matched{}, transforms{};
    float poseError{},hipError{};
    struct Pins {
        IL& il; std::vector<void*> refs;
        void* Keep(void* obj){
            auto* ref=obj?il.gcNew(obj,true):nullptr;
            if(!ref) return nullptr;
            refs.push_back(ref);
            return il.gcTarget(ref);
        }
        ~Pins(){for(auto* ref:refs) il.gcFree(ref);}
    };
    bool Mode(IL& il,int value){
        void* args[]{&value};
        return il.InvokeSetter(setMode,&graph,args) && il.ReadValue<int>(getMode,&graph,-1)==value;
    }
    bool Ours(IL& il){
        if(links.empty() || !il.ReadBool(nodeValid,&root)) return false;
        int port=0;void* args[]{&port};
        return il.ReadValue<Handle>(getInput,&root,{},args)==links.back().node;
    }
    void Detach(IL& il){
        if(graph.ptr && il.ReadBool(valid,&graph)){
            int port=0;
            if(Ours(il)){
                void* args[]{&root,&port};
                il.InvokeSetter(disconnect,&graph,args);
            }
            void* input[]{&port};
            if(resized && il.ReadBool(nodeValid,&root) && !il.ReadValue<Handle>(getInput,&root,{},input).ptr){
                void* args[]{&originalInputs};
                il.InvokeSetter(setCount,&root,args);
            }
            for(auto it=links.rbegin();it!=links.rend();++it){
                if(!il.ReadBool(nodeValid,&it->node)) continue;
                void* args[]{&it->node};
                il.InvokeSetter(destroy,&graph,args);
            }
        }
        for(auto& l:links) if(l.job){
            if(binder && !il.ReadBool(nodeValid,&l.node)){
                void* args[]{il.gcTarget(l.job)};
                il.InvokeSetter(releaseJob,il.gcTarget(binder),args);
            }
            il.gcFree(l.job);
        }
        links.clear();
        if(binder) il.gcFree(binder);
        if(component){
            void* args[]{il.gcTarget(component)};
            if(args[0]) il.Invoke(destroyObject,nullptr,args);
            il.gcFree(component);
        }
        binder=component=nullptr;resized=attached=false;
    }
public:
    bool Connected()const{return attached;}
    void Bind(IL& il,void* animation,void* animator,const std::vector<void*>& items){
        const actor_parameter_probe::Reflection ref;
        auto* player=ref.Object(animation,"_animationPlayer");
        auto* graphClass=il.FindClass("UnityEngine.Playables","PlayableGraph");
        auto* handleClass=il.FindClass("UnityEngine.Playables","PlayableHandle");
        auto* campus=il.FindClass("ActorAnimation","CampusActorAnimationJob");
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        state="graph_api";
        if(!module || !player || !animator || !graphClass || !handleClass || !campus || !il.arrayNew) return;
        auto size=reinterpret_cast<int(*)(void*,uint32_t*)>(GetProcAddress(module,"il2cpp_class_value_size"));
        auto fromType=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_class_from_type"));
        auto put=reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(module,"il2cpp_field_set_value"));
        auto make=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_object_new"));
        uint32_t alignment{};
        if(!size || size(graphClass,&alignment)!=sizeof(Handle) || size(handleClass,&alignment)!=sizeof(Handle)) return;
        auto* boxed=il.Invoke(il.classGetMethod(ref.objectClass(player),"GetPlayableGraph",0),player);
        if(!boxed || ref.objectClass(boxed)!=graphClass) return;
        std::memcpy(&graph,il.objectUnbox(boxed),sizeof(graph));
        valid=il.classGetMethod(graphClass,"IsValid",0);
        nodeValid=il.classGetMethod(handleClass,"IsValid",0);
        setMode=il.classGetMethod(graphClass,"SetTimeUpdateMode",1);
        getMode=il.classGetMethod(graphClass,"GetTimeUpdateMode",0);
        evaluate=il.FindMethodWithParams(graphClass,"Evaluate",1,"Single");
        auto* getRoot=il.classGetMethod(graphClass,"GetRootPlayableInternal",1);
        auto* jobType=il.classGetMethod(handleClass,"GetJobType",0);
        auto* expected=il.typeGetObject(il.classGetType(campus));
        if(!expected || !il.ReadBool(valid,&graph) || !setMode || !evaluate) return;
        originalMode=il.ReadValue<int>(getMode,&graph,-1);
        manualMode=StageActorRuntime::ManualMode(il);
        if(manualMode<0) return;
        state="campus_root";
        int count=il.ReadValue<int>(il.classGetMethod(graphClass,"GetRootPlayableCount",0),&graph);
        if((count < 1) || (count > 64) || (originalMode < 0)) return;
        roots=count;
        for(int i=0;i<count;i++){
            void* args[]{&i};
            auto h=il.ReadValue<Handle>(getRoot,&graph,{},args);
            if(il.ReadBool(nodeValid,&h) && il.Invoke(jobType,&h)==expected){
                ++matched; if(!root.ptr) root=h;
            }
        }
        if(!root.ptr) return;
        state="rig_api";
        if(!make || !put || !fromType || !ref.getField || !ref.fieldType) return;
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* unityObject=il.FindClass("UnityEngine","Object");
        auto* ext=il.FindClass("UnityEngine.Animations","AnimatorJobExtensions");
        auto rig=[&](const char* type){return il.FindClass("UnityEngine.Animations.Rigging",type);};
        auto* blend=rig("BlendConstraint");
        auto* syncJob=rig("BlendConstraintJob");
        auto* dataType=rig("BlendConstraintData");
        auto* readOnly=rig("ReadOnlyTransformHandle");
        auto* scalar=rig("FloatProperty");
        if(!go || !unityObject || !ext || !blend || !syncJob || !dataType || !readOnly || !scalar) return;
        auto* add=il.FindMethodWithParams(go,"AddComponent",1,"System.Type");
        auto* get=il.FindMethodWithParams(go,"GetComponent",1,"System.Type");
        destroyObject=il.FindMethodWithParams(unityObject,"Destroy",1,"Object");
        auto* owner=il.Invoke(il.mComponentGetGo,animator);
        void* compArgs[]{il.typeGetObject(il.classGetType(blend))};
        auto* sceneBind=il.classGetMethod(ext,"BindSceneTransform",2);
        auto* weightBind=il.classGetMethod(scalar,"Bind",3);
        if(!get || !add || !owner || !destroyObject || !sceneBind || !weightBind || il.Invoke(get,owner,compArgs)) return;
        auto* connect=il.classGetMethod(graphClass,"ConnectInternal",4);
        disconnect=il.classGetMethod(graphClass,"DisconnectInternal",2);
        destroy=il.classGetMethod(graphClass,"DestroyPlayableInternal",1);
        getInput=il.classGetMethod(handleClass,"GetInputHandle",1);
        setCount=il.classGetMethod(handleClass,"SetInputCount",1);
        auto* inputCount=il.classGetMethod(handleClass,"GetInputCount",0);
        auto* setWeight=il.classGetMethod(handleClass,"SetInputWeightFromIndex",2);
        if(!connect || !disconnect || !destroy || !inputCount || !setCount || !getInput || !setWeight) return;
        originalInputs=il.ReadValue<int>(inputCount,&root,-1);
        if(originalInputs!=0 || matched!=1){state="occupied";return;}
        state="component";
        auto* holder=il.Invoke(add,owner,compArgs);
        if(!holder) return;
        component=il.gcNew(holder,false);
        struct Rollback {
            AnimatorGraph& self; IL& il;
            ~Rollback(){if(!self.attached)self.Detach(il);}
        } rollback{*this,il};
        Pins pins{il};
        if(!il.InvokeSetter(il.classGetMethod(blend,"Reset",0),holder,nullptr)) return;
        auto* b=il.Invoke(il.classGetMethod(blend,"UnityEngine.Animations.Rigging.IRigConstraint.get_binder",0),holder);
        if(!b) return;
        binder=il.gcNew(b,false);
        state="binder";
        auto* cls=ref.objectClass(b);
        auto* create=il.classGetMethod(cls,"UnityEngine.Animations.Rigging.IAnimationJobBinder.Create",3);
        auto* playable=il.classGetMethod(cls,"UnityEngine.Animations.Rigging.IAnimationJobBinder.CreatePlayable",2);
        releaseJob=il.classGetMethod(cls,"UnityEngine.Animations.Rigging.IAnimationJobBinder.Destroy",1);
        auto* assignWeight=il.classGetMethod(syncJob,"set_jobWeight",1);
        auto* data=pins.Keep(make(dataType));
        if(!data || !create || !playable || !releaseJob || !assignWeight) return;
        auto* instance=il.objectUnbox(data);
        state="properties";
        auto toggle=[&](const char* key,bool value){
            void* args[]{&value};
            return il.InvokeSetter(il.classGetMethod(dataType,key,1),instance,args);
        };
        if(!toggle("set_blendPosition",true) || !toggle("set_blendRotation",true) ||
           !toggle("set_maintainPositionOffsets",false) || !toggle("set_maintainRotationOffsets",false)) return;
        auto* dataField=ref.getField(blend,"m_Data");
        if(!dataField || fromType(ref.fieldType(dataField))!=dataType) return;
        put(holder,dataField,instance);
        float full=1.f; void* weightArgs[]{&full};
        if(!il.InvokeSetter(il.classGetMethod(blend,"set_weight",1),holder,weightArgs)) return;
        void* bindArgs[]{animator,holder,il.stringNew("m_Weight")};
        auto* weight=pins.Keep(il.Invoke(weightBind,nullptr,bindArgs));
        if(!weight || ref.objectClass(weight)!=scalar) return;
        auto valueField=[&](void* obj,const char* field,void* boxed){
            if(!obj || !boxed) return false;
            int kind{};
            auto* f=ref.Field(obj,field,kind);
            if(!f || kind!=0x11 || fromType(ref.fieldType(f))!=ref.objectClass(boxed)) return false;
            put(obj,f,il.objectUnbox(boxed));
            return true;
        };
        auto connectTo=[&](Handle source,Handle& destination){
            int port=0;void* onePort[]{&port};
            if(il.ReadValue<int>(inputCount,&destination,-1)==0){
                int one=1;void* change[]{&one};
                if(!il.InvokeSetter(setCount,&destination,change)) return false;
                if(destination==root) resized=true;
            }
            void* args[]{&source,&port,&destination,&port};
            il.Invoke(connect,&graph,args);
            void* assign[]{&port,&full};
            return il.ReadValue<Handle>(getInput,&destination,{},onePort)==source &&
                il.InvokeSetter(setWeight,&destination,assign);
        };
        for(auto* bone:items){
            state="data";
            void* arguments[]{bone};
            for(auto* field:{"set_constrainedObject","set_sourceObjectA","set_sourceObjectB"})
                if(!il.InvokeSetter(il.classGetMethod(dataType,field,1),instance,arguments)) return;
            state="create_job";
            void* createArgs[]{animator,data,holder};
            auto* value=pins.Keep(il.Invoke(create,b,createArgs));
            if(!value || ref.objectClass(value)!=syncJob) return;
            state="bind_scene";
            // Both sources sample the final transform, never the masked stream.
            auto* reader=pins.Keep(make(readOnly));
            void* bind[]{animator,bone};
            auto* scene=pins.Keep(il.Invoke(sceneBind,nullptr,bind));
            if(!valueField(reader,"m_SceneHandle",scene) || !valueField(value,"sourceA",reader) ||
               !valueField(value,"sourceB",reader)) return;
            void* w[]{il.objectUnbox(weight)};
            if(!il.InvokeSetter(assignWeight,il.objectUnbox(value),w)) return;
            state="create_node";
            void* playArgs[]{&graph,value};
            auto* node=il.Invoke(playable,b,playArgs);
            if(!node || size(ref.objectClass(node),&alignment)!=sizeof(Handle)) return;
            Handle h{};
            std::memcpy(&h,il.objectUnbox(node),sizeof(Handle));
            if(!il.ReadBool(nodeValid,&h)) return;
            links.push_back({h,il.gcNew(value,false)});
            state="link";
            if(links.size()>1 && !connectTo(links[links.size()-2].node,links.back().node)) return;
            ++transforms;
        }
        state="attach";
        if(links.empty() || !connectTo(links.back().node,root)) return;
        attached=true;
        state="connected";
    }
    bool Step(IL& il,float time,bool playing,bool jump){
        if(!root.ptr || originalMode<0 || !il.ReadBool(valid,&graph) || !il.ReadBool(nodeValid,&root)){
            if(attached){state="released";Detach(il);}
            return false;
        }
        if(attached && !Ours(il)){
            state="reassigned";
            Detach(il);
        }
        if(!attached && playing){
            if(manual && Mode(il,originalMode)) manual=false;
            last=time;
            return false;
        }
        if(manual && il.ReadValue<int>(getMode,&graph,-1)!=manualMode) manual=false;
        if(!manual){
            manual=Mode(il,manualMode);
            if(!manual){if(attached){state="clock_failed";Detach(il);}return false;}
        }
        if(!attached) return false;
        if(StageActorRuntime::Hold(jump,last==time)) return false;
        float dt=jump || last<0?StageActorRuntime::fixedStep:StageActorRuntime::Delta(time-last);
        last=time;
        void* args[]{&dt};
        if(!il.InvokeSetter(evaluate,&graph,args)){
            state="evaluate_failed";Detach(il);
            if(playing && Mode(il,originalMode)) manual=false;
            return false;
        }
        ++steps;
        return true;
    }
    void Measure(Quaternion before,Quaternion after,Vector3 delta){
        hipError=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);
        poseError=1.f-std::min(1.f,std::abs(Quaternion::Dot(before,after)));
    }
    void Clear(IL& il){
        Detach(il);
        if(manual && graph.ptr && il.ReadBool(valid,&graph)) Mode(il,originalMode);
        *this={};
    }
    std::string Status(float headDelta)const{
        auto n=[](auto v){return std::to_string(v);};
        return std::string(R"({"state":")")+state+R"(","roots":)"+n(roots)+R"(,"matched":)"+n(matched)+
            R"(,"mode":)"+n(manualMode)+R"(,"bones":)"+n(transforms)+R"(,"manual":)"+n(manual)+
            R"(,"verified":)"+n(attached && manual && steps && poseError<.001f && hipError<.02f && headDelta<.02f)+
            R"(,"steps":)"+n(steps)+R"(,"error":)"+n(poseError)+R"(,"hip":)"+n(hipError)+"}";
    }
};
} // namespace GakuStage::external
