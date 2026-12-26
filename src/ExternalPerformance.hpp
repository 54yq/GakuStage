#pragma once
#include "ExternalGround.hpp"
#include "ExternalHandTracks.hpp"
#include "ExternalFaceBinding.hpp"
#include <map>
#include <set>
#include "StageSkirtContact.hpp"
#include "ExternalSceneForces.hpp"
#include "ExternalAnimatorGraph.hpp"
#include "ExternalCostumeShadow.hpp"
#include "StageOutputCamera.hpp"
#include "StageHeadHold.hpp"
#include "StageSceneDriver.hpp"
#include "StageFaceOwnership.hpp"
#include "PhotographyLighting.hpp"
#include "ExternalReflection.hpp"
#include "RoarAudio.hpp"

namespace GakuStage::external {
using IL = UnityIl2CppBridge;

struct Tracks {
    struct Body { int place{}; MotionClip clip; std::array<std::vector<source_vmd::BoneKey>,2> hands; };
    std::vector<Body> bodies;
    bool director{};
    std::string directorName;
    CameraTrack camera;
    std::filesystem::path wav;
    std::string cameraFile, audioFile;
    int cameraPlace{};
    std::array<Vector3,10> offsets{};
    std::array<float,10> headings{};
    std::array<Vector3,10> formation{};
    Vector3 anchorOffset;
    float yaw{};
    bool absolute{};
    float duration{}, audioSeconds{};
    bool authoredLayout{}, autoLayout{};
    EnvironmentalChannels::Sample sceneForces{};
    // Leave authored formations and world-space tracks alone. Recentered
    // clips without registration otherwise all start inside the lead actor.
    void ArrangeUnregistered(){
        if(authoredLayout || absolute) return;
        const Vector3 positions[]={{}, {-1.45f,0,-.55f},{1.45f,0,-.55f},
            {-.75f,0,-2.f},{.75f,0,-2.f},{-2.25f,0,-2.f},{2.25f,0,-2.f},
            {0,0,-3.45f},{-1.5f,0,-3.45f},{1.5f,0,-3.45f}};
        int role=0;
        Vector3 lead;
        for(size_t i=0;i<bodies.size();++i){
            auto& root=bodies[i].clip.root_positions;
            if(root.empty()) continue;
            if(!role++) {lead=root.front();continue;}
            const auto d=root.front()-lead;
            if(d.x*d.x+d.z*d.z>.09f) return;
        }
        if(role<2) return;
        autoLayout=true;
        role=0;
        for(size_t i=0;i<bodies.size();++i)
            if(!bodies[i].clip.root_positions.empty()) offsets[i]=positions[role++];
    }
    std::vector<std::string> motionFiles;
    bool Load(const ExternalPackages& library, const std::string& id, const GakuMotion::jsonlite::Value& params) {
        auto point=[&](std::string prefix){
            return Vector3{params.FloatPath(prefix+"x",0),params.FloatPath(prefix+"y",0),params.FloatPath(prefix+"z",0)};
        };
        if(!EnvironmentalChannels::Preset(params,sceneForces)) return false;
        if(id==meni::bundle) std::copy_n(origins,10,formation.begin());
        bool preset=params.Find("formation")!=nullptr;
        authoredLayout=preset || id==meni::bundle || params.Find("placements");
        for(int i=0;preset && i<10;i++){
            auto key=std::string("formation.Place")+(i<9?"0":"")+std::to_string(i+1)+".";
            formation[i]=point(key);
            if(!CameraFinite(formation[i])) return false;
        }
        absolute=params.BoolPath("absolute",false);
        anchorOffset=point("origin.");
        yaw=params.FloatPath("origin.yaw",0);
        if(!CameraFinite(anchorOffset) || !std::isfinite(yaw)) return false;
        for(int i=0;i<10;i++){
            std::string key="placements."+std::to_string(i)+".";
            offsets[i]=point(key);
            headings[i]=params.FloatPath(key+"yaw",0);
            if(!CameraFinite(offsets[i]) || !std::isfinite(headings[i])) return false;
        }
        director=params.BoolPath("embeddedTimeline",false);
        directorName=params.StringPath("director","");
        duration=params.FloatPath("durationSeconds",0.f);
        if(!std::isfinite(duration) || duration<0) return false;
        auto file=[&](const std::string& path,const char* folder,const char* suffix) {
            if(!path.starts_with(folder) || !path.ends_with(suffix)) return std::filesystem::path{};
            return library.Asset(id,path);
        };
        auto slot=[](const std::string& name) {
            for(int i=1;i<=10;i++) if(name.find(std::string("/Place")+(i<10?"0":"")+std::to_string(i)+"/")!=name.npos) return i;
            return 0;
        };
        for(int i=0;i<10;i++) {
            const auto key="motion"+std::to_string(i);
            auto path=params.StringPath(key.c_str(),"");
            if(path.empty()) continue;
            while(motionFiles.size()<size_t(i)){motionFiles.emplace_back();bodies.emplace_back();}
            auto& body=bodies.emplace_back();
            body.place=slot(path);
            if(!body.place && id!=meni::bundle) body.place=i+1;
            if(!body.clip.LoadFromFile(MotionPathToUtf8(file(path,"Motions/",".gkclip")),nullptr,32*1024*1024) ||
                !body.clip.IsLocalDeltaStream() || body.clip.version<2 || body.clip.bones.front().humanoid_id!=0 ||
                std::any_of(body.clip.bones.begin(),body.clip.bones.end(),[](auto& b){return b.humanoid_id>54;})) return false;
            duration=std::max(duration,body.clip.duration_seconds);
            if(id==meni::bundle && path.ends_with("/motion.gkclip")){
                const auto source=library.Asset(id,path.substr(0,path.rfind('/')+1)+"source.vmd");
                if(!source.empty()) body.hands=source_vmd::LoadHandAttachments(source);
            }
            motionFiles.push_back(path);
        }
        ArrangeUnregistered();
        cameraFile=params.StringPath("camera","");
        if(!cameraFile.empty()){
            if(!camera.Load(MotionPathToUtf8(file(cameraFile,"Cameras/",".gkcamera")))) return false;
            cameraPlace=slot(cameraFile);
            duration=std::max(duration,float(camera.frames.size())/camera.fps);
        }
        audioFile=params.StringPath("audio","");
        if(!audioFile.empty()){
            wav=file(audioFile,"Audio/",".wav");
            std::error_code ec;
            if(wav.empty() || std::filesystem::file_size(wav,ec)>256ull*1024*1024 || ec) return false;
            std::ifstream stream(wav,std::ios::binary);
            char header[12]{};
            if(!stream.read(header,12) || memcmp(header,"RIFF",4) || memcmp(header+8,"WAVE",4)) return false;
            while(stream) {
                char tag[4]; uint32_t size{};
                if(!stream.read(tag,4) || !stream.read((char*)&size,4)) break;
                if(!memcmp(tag,"fmt ",4) && size>=16) {
                    stream.seekg(8,std::ios::cur);
                    uint32_t rate{};
                    if(stream.read((char*)&rate,4) && rate) { audioSeconds=float(std::filesystem::file_size(wav,ec))/rate; duration=std::max(duration,audioSeconds); }
                    break;
                }
                stream.seekg(int64_t(size)+(size&1),std::ios::cur);
            }
        }
        return duration<=86400;
    }
};

struct Show {
    ReflectionLayers reflections;
    std::unique_ptr<Tracks> tracks;
    RoarAudio audio;
    StageOutputCamera output;
    uint64_t actorWrites{};
    StageActorRuntime runtime;
    void Reapply(IL& il,void* controller,float time){
        if(!il.OnRuntimeThread() || !scene || changed || !tracks || !issue.empty()) return;
        const auto savedBound=bound, savedHidden=hidden;
        for(size_t i=0;i<tracks->bodies.size();i++) {
            const auto who=ActorIndex(i);
            if(who>=actors.size())continue;
            auto& a=actors[who];
            if(!a.taken || !a.controller || il.gcTarget(a.controller)!=controller) continue;
            forces.Tick(il,true);
            Pose(il,a,tracks->bodies[i],time);
            uint32_t hash=2166136261u;
            for(auto& h:a.hair){
                auto q=il.ReadValue<Quaternion>(getLocal,il.gcTarget(h.handle));
                for(float f:{q.x,q.y,q.z,q.w}) hash=(hash^static_cast<uint32_t>(std::lround(f*10000.f)))*16777619u;
            }
            a.hairHash=hash;
            runtime.RefreshAO(il,controller);
            ++actorWrites;
        }
        bound=savedBound;hidden=savedHidden;
    }
    bool changed{}, seek{}, ground{}, first=true,second=true,props=true;
    int gain=75, contacts{}, lit{}, hidden{}, bound{}, propCount{};
    std::string issue;
    float height{};
    struct Bone {void* handle{}; Quaternion saved;};

    struct Actor {
        void* controller{}; void* face{}; void* animator{};
        std::array<Bone,55> bones{};
        std::vector<FaceBinding> weights;
        std::string label;
        int mouthMatched{},mouthFailures{},mouthApplied{};
        float mouthPeak{};
        StageFaceOwnership::ExternalChannels sceneFace;
        StageSceneDriver gazeDriver, lookDriver;
        bool eyeTrack{};
        std::vector<void*> renderers;
        struct Strand {void* handle; Quaternion sample;};
        std::vector<Strand> hair;
        uint64_t hairSteps{};
        uint32_t hairHash{};
        float hairAngle{};
        AnimatorGraph graph;
        SkirtContact skirt;
        Vector3 hips, previous;
        void* pivot{};
        Vector3 home,offset;
        float headError{}, pivotError{};
        bool rootMotion{};
        Vector3 err, ctrlErr;
        void* animation{};
        int id{}, resets{};
        float lift{}, foot{};
        bool grounded{}, positioned{};
        bool taken{}, invisible{};
        float speed{};
    };
    CostumeShadow costumeShadow;
    bool suppressCostumeShadow=true;
    int lipOffsetMs{}, lipStrength=100;
    // Slot -> current scene actor index. -1 explicitly leaves a slot empty.
    std::array<int,10> cast{};
    bool manualCast{};
    size_t ActorIndex(size_t slot) const {
        return !manualCast?slot:slot<cast.size()?size_t(cast[slot]):size_t(-1);
    }
    size_t SlotFor(size_t actor) const {
        if(!manualCast)return actor;
        const auto it=std::find(cast.begin(),cast.end(),int(actor));
        return it==cast.end()?size_t(-1):size_t(it-cast.begin());
    }
    bool SetCast(const GakuMotion::jsonlite::Value& data){
        if(data.BoolPath("automatic",false)){manualCast=false;changed=true;return true;}
        auto next=cast;
        std::set<int> ids;
        for(int i=0;i<10;i++){
            auto name="actor"+std::to_string(i);
            const int id=data.IntPath(name.c_str(),0);
            next[i]=-1;
            if(!id)continue;
            auto it=std::find_if(actors.begin(),actors.end(),[&](auto& a){return a.id==id;});
            if(it==actors.end() || !ids.insert(id).second)return false;
            next[i]=int(it-actors.begin());
        }
        cast=next;manualCast=true;changed=true;return true;
    }
    SceneForces forces;
    int photography{}, backdrop{};
    void *resetSkin{}, *setAnimatorRoot{}, *getApplyRoot{}, *setApplyRoot{};
    void ResetSkin(IL& il,Actor& a){
        if(resetSkin && Alive(il,a.animation) && runtime.Reset(il,il.gcTarget(a.animation),resetSkin)) ++a.resets;
    }
    StageHeadHold faceApi;
    StageFaceOwnership faceOwnership;
    void *getSceneEnabled{}, *setSceneEnabled{}, *getEffector{}, *photoLook{}, *lookActor{}, *photoEffector{}, *activeInHierarchy{};
    void HoldSceneInputs(IL& il, Actor& a) {
        if (!Alive(il,a.controller)) return;
        auto* actor = il.gcTarget(a.controller);
        faceOwnership.HoldExternal(il,a.sceneFace,actor);
        if (!a.eyeTrack || !getSceneEnabled || !setSceneEnabled) return;
        // Resolve on takeover. Do not enumerate the scene on every pose update.
        if (!a.taken && photoLook && lookActor) {
            PhotographyLighting::VisitSceneComponents(il,photoLook,photography,[&](void* driver,void*) {
                if (!a.lookDriver.handle && il.Invoke(lookActor,driver)==actor)
                    a.lookDriver.Hold(il,driver,alive,getSceneEnabled,setSceneEnabled);
            });
        } else if (a.lookDriver.handle) {
            a.lookDriver.Hold(il,il.gcTarget(a.lookDriver.handle),alive,getSceneEnabled,setSceneEnabled);
        }
        if (!a.gazeDriver.handle && getEffector && photoEffector) {
            auto* source = il.Invoke(getEffector, actor);
            const actor_parameter_probe::Reflection reflect;
            if (source && reflect.objectClass && reflect.objectClass(source)==photoEffector)
                a.gazeDriver.Hold(il,source,alive,getSceneEnabled,setSceneEnabled);
        } else if (a.gazeDriver.handle) {
            a.gazeDriver.Hold(il,il.gcTarget(a.gazeDriver.handle),alive,getSceneEnabled,setSceneEnabled);
        }
    }
    std::vector<Actor> actors;
    struct View {void* camera{}; void* transform{}; Vector3 position; Quaternion rotation; float fov{}; float size{}; bool ortho{};} view;
    int scene{};
    void *getPos{}, *getRot{}, *getLocal{}, *setLocal{}, *setPos{}, *setRot{}, *getTransform{}, *getSpeed{}, *setSpeed{};
    void *getFov{}, *setFov{}, *getSize{}, *setSize{}, *getOrtho{}, *setOrtho{}, *alive{};
    Vector3 origin, actorOrigin;
    Quaternion basis;
    bool meni{};
    bool example{};
    int frameLimit=5012;
    float customDuration{};
    void SetDuration(float seconds){
        frameLimit=example?5012:std::clamp(int(std::ceil(std::clamp(seconds,0.f,86400.f)*30.f)),1,2592000);
    }
    bool Alive(IL& il,void* ref) {
        if(!ref) return false;
        void* args[]{il.gcTarget(ref)};
        return args[0] && il.ReadValue<bool>(alive,nullptr,false,args);
    }
    static void Free(IL& il,void*& ref){ if(ref) il.gcFree(ref); ref=nullptr; }
    template<class T> static bool Set(IL& il,void* method,void* ref,T value) {
        void* args[]{&value};
        return ref && il.InvokeSetter(method,il.gcTarget(ref),args);
    }
    Vector3 Start(int place) const {
        return origin + (tracks && place>0 && place<=10 ? basis.Rotate(tracks->formation[place-1]) : Vector3{});
    }
    void Hide(IL& il,Actor& actor,bool hide) {
        if(actor.invisible==hide) return;
        for(auto h:actor.renderers) if(Alive(il,h)) Set(il,il.mRendererSetEnabled,h,!hide);
        actor.invisible=hide;
    }
    void ReleaseCamera(IL& il) {
        if(Alive(il,view.camera)){
            Set(il,setPos,view.transform,view.position);
            Set(il,setRot,view.transform,view.rotation);
            Set(il,setFov,view.camera,view.fov);
            Set(il,setOrtho,view.camera,view.ortho);
            Set(il,setSize,view.camera,view.size);
        }
        Free(il,view.transform); Free(il,view.camera);
        output.Clear(il);
    }
    void ReleasePose(IL& il) {
        costumeShadow.Apply(il,false);
        forces.End(il);
        for(auto& actor:actors){
            Hide(il,actor,false);
            if(!actor.taken) continue;
            actor.graph.Clear(il);
            if(actor.rootMotion && Alive(il,actor.animator)) Set(il,setApplyRoot,actor.animator,true);
            actor.rootMotion=false;
            if(Alive(il,actor.face)) for(auto& weight:actor.weights)
                faceApi.ApplyFaceWeight(il,il.gcTarget(actor.face),weight.index,weight.saved);
            for(auto& b:actor.bones) if(Alive(il,b.handle)) Set(il,setLocal,b.handle,b.saved);
            if(Alive(il,actor.pivot)) Set(il,setLocalPos,actor.pivot,actor.home);
            Free(il,actor.pivot);
            if(Alive(il,actor.bones[0].handle)) Set(il,setPos,actor.bones[0].handle,actor.hips);
            if(Alive(il,actor.animator)) Set(il,setSpeed,actor.animator,actor.speed);
            ResetSkin(il,actor);
            actor.positioned=false;
            actor.hairSteps=actor.hairHash=0;
            actor.hairAngle=actor.headError=actor.pivotError=0;
            faceOwnership.ReleaseExternal(il,faceApi,actor.sceneFace);
            actor.lookDriver.Release(il,alive,getSceneEnabled,setSceneEnabled);
            actor.gazeDriver.Release(il,alive,getSceneEnabled,setSceneEnabled);
            actor.eyeTrack=false;
            actor.weights.clear();
            actor.mouthMatched=actor.mouthApplied=actor.mouthFailures=0;actor.mouthPeak=0;
            actor.taken=actor.grounded=false;
        }
        ReleaseCamera(il);
        audio.Reset(); bound=hidden=0;
    }
    void BindActors(IL& il,int owner,void* primary){
        auto* actorClass=il.FindClass("Campus.Common","CampusActorController");
        auto* anim=il.FindClass("UnityEngine","Animator");
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* face=il.FindClass("VL.FaceSystem","VLActorFaceModel");
        if(!actorClass || !anim || !go) return;
        auto* child=il.FindMethodWithParams(go,"GetComponentInChildren",1,"System.Type");
        auto* children=il.FindMethodWithParams(go,"GetComponentsInChildren",2,"System.Type","Boolean");
        auto* bone=il.FindMethodWithParams(anim,"GetBoneTransform",1,"HumanBodyBones");
        auto* active=il.classGetMethod(go,"get_activeInHierarchy",0);
        activeInHierarchy=active;
        setAnimatorRoot=il.classGetMethod(anim,"set_rootPosition",1);
        getApplyRoot=il.classGetMethod(anim,"get_applyRootMotion",0);
        setApplyRoot=il.classGetMethod(anim,"set_applyRootMotion",1);
        getSpeed=il.classGetMethod(anim,"get_speed",0); setSpeed=il.classGetMethod(anim,"set_speed",1);
        auto* objClass=il.FindClass("UnityEngine","Object");
        auto* getId=objClass?il.classGetMethod(objClass,"GetInstanceID",0):nullptr;
        auto* animation=il.FindClass("Campus.Common","CampusActorAnimation");
        resetSkin=animation?il.classGetMethod(animation,"ResetDynamicSkin",0):nullptr;
        const actor_parameter_probe::Reflection reflect;
        faceApi.Resolve(il);
        faceOwnership.Resolve();
        auto* behaviour=il.FindClass("UnityEngine","Behaviour");
        getSceneEnabled=behaviour?il.classGetMethod(behaviour,"get_enabled",0):nullptr;
        setSceneEnabled=behaviour?il.classGetMethod(behaviour,"set_enabled",1):nullptr;
        getEffector=il.classGetMethod(actorClass,"GetCurrentCustomLookAtEffector",0);
        photoEffector=il.FindClass("Campus.Common","CampusCustomLookAtEffector");
        photoLook=il.FindClass("Campus.Photography","PhotographyActorLookAtController");
        auto* descriptor=il.classGetMethod(actorClass,"get_descriptor",0);
        auto* hierarchy=il.FindClass("UnityEngine","Transform");
        auto* parent=hierarchy?il.classGetMethod(hierarchy,"get_parent",0):nullptr;
        auto* baseLook=il.FindClass("Campus.Common.LookAt","CampusActorLookAtController");
        lookActor=baseLook?il.classGetMethod(baseLook,"get_Actor",0):nullptr;
        PhotographyLighting::VisitSceneComponents(il,actorClass,owner,[&](void* ctrl,void* obj){
            if(!il.ReadBool(active,obj) || actors.size()>=60) return;
            void* args[]{il.typeGetObject(il.classGetType(anim))};
            auto* animator=il.Invoke(child,obj,args);
            if(!animator || std::any_of(actors.begin(),actors.end(),[&](auto& a){return a.animator && il.gcTarget(a.animator)==animator;})) return;
            void* idArgs[1]{};
            int zero=0; idArgs[0]=&zero;
            if(!il.Invoke(bone,animator,idArgs)) return;
            auto& a=actors.emplace_back();
            a.controller=il.gcNew(ctrl,false);
            a.id=getId?il.ReadValue<int>(getId,ctrl):0;
            auto* desc=descriptor?il.Invoke(descriptor,ctrl):nullptr;
            auto* klass=desc && reflect.objectClass?reflect.objectClass(desc):nullptr;
            for(auto field:{"get_face","get_head","get_body"}){
                auto* getter=klass?il.classGetMethod(klass,field,0):nullptr;
                if(!getter)continue;
                auto code=LiveBundleMountRunner::ReadString(il.Invoke(getter,desc));
                if(code.find(L"chr_")!=code.npos){a.label=MotionPathToUtf8(code);break;}
            }
            for(auto* node=il.Invoke(getTransform,obj);node;node=il.Invoke(parent,node)){
                auto* ownerGo=il.Invoke(il.mComponentGetGo,node);
                if(!ownerGo)break;
                auto label=MotionPathToUtf8(LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,ownerGo)));
                if(a.label.empty() && label.find("chr_")!=label.npos)a.label=label;
                if(label.find("GakuActors[")!=label.npos){a.label+=" | preset:"+label;break;}
            }
            if(resetSkin){
                void* type[]{il.typeGetObject(il.classGetType(animation))};
                auto* component=il.Invoke(child,obj,type);
                auto* rig=component?reflect.Object(component,"_actorAnimationRig"):nullptr;
                if(rig && reflect.Object(rig,"_animator")==animator) a.animation=il.gcNew(component,false);
            }
            a.animator=il.gcNew(animator,false);
            for(int i=0;i<55;i++){
                void* params[]{&i};
                if(auto* t=il.Invoke(bone,animator,params)) a.bones[i].handle=il.gcNew(t,false);
            }
            if(auto* swing=il.FindClass("ActorAnimation","ActorSwingDynamicBone")){
                bool all=false;
                void* params[]{il.typeGetObject(il.classGetType(swing)),&all};
                auto* list=il.Invoke(children,obj,params);
                auto* component=il.FindClass("UnityEngine","Component");
                auto* transform=component?il.classGetMethod(component,"get_transform",0):nullptr;
                if(list && transform){
                    auto** values=reinterpret_cast<void**>(static_cast<char*>(list)+32);
                    for(uintptr_t i=0;i<il.arrayLength(list) && a.hair.size()<8;++i){
                        auto name=LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,values[i]));
                        if(name.find(L"Hair")==name.npos) continue;
                        if(auto* joint=il.Invoke(transform,values[i]))
                            if(auto* ref=il.gcNew(joint,false)) a.hair.push_back({ref,{}});
                    }
                }
            }
            a.skirt.Bind(il,obj,children,a.bones);
            auto* root=il.Invoke(getTransform,obj);
            if(face) if(auto* model=faceApi.FindFaceModel(il,root)) a.face=il.gcNew(model,false);
            bool inactive=false;
            void* pars[]{il.typeGetObject(il.classGetType(il.cRenderer)),&inactive};
            auto* list=il.Invoke(children,obj,pars);
            if(list){
                auto** items=reinterpret_cast<void**>(static_cast<char*>(list)+32);
                for(uintptr_t k=0;k<il.arrayLength(list);k++) if(items[k] && il.ReadBool(il.mRendererGetEnabled,items[k]))
                    if(auto* ref=il.gcNew(items[k],false)) a.renderers.push_back(ref);
            }
            if(ctrl==primary && actors.size()>1) std::rotate(actors.begin(),actors.end()-1,actors.end());
        });
        if(actors.empty()) return;
        auto& a=actors.front();
        auto pos=[&](int i){ auto h=a.bones[i].handle; return h?il.ReadValue<Vector3>(getPos,il.gcTarget(h)):Vector3{}; };
        auto l=pos(5),r=pos(6);
        origin={(l.x+r.x)*.5f,std::min(l.y,r.y),(l.z+r.z)*.5f};
        actorOrigin=origin;
        auto* renderer=il.classGetMethod(il.cRenderer,"get_bounds",0);
        struct Bounds { Vector3 center,extent; };
        float low=INFINITY,high=-INFINITY;
        for(auto h:a.renderers){
            auto b=il.ReadValue<Bounds>(renderer,il.gcTarget(h));
            if(b.extent.y>0 && b.extent.y<2.5f){
                low=std::min(low,b.center.y-b.extent.y); high=std::max(high,b.center.y+b.extent.y);
            }
        }
        height=std::isfinite(high-low)?high-low:0.f;
    }
    void Take(IL& il,Actor& a,const MotionClip& clip){
        for(auto& b:a.bones) if(b.handle) b.saved=il.ReadValue<Quaternion>(getLocal,il.gcTarget(b.handle));
        a.hips=il.ReadValue<Vector3>(getPos,il.gcTarget(a.bones[0].handle));
        std::array<Vector3,21> offsets{};
        std::array<bool,21> present{};
        for(int id:{0,1,2,3,4,5,6,19,20}) if(auto h=a.bones[id].handle){
            offsets[id]=il.ReadValue<Vector3>(getLocalPos,il.gcTarget(h));
            present[id]=true;
        }
        a.grounded=ComputeClipGroundLift(clip,offsets,present,a.lift);
        if(!a.grounded) a.lift=a.hips.y-actorOrigin.y;
        a.speed=il.ReadValue<float>(getSpeed,il.gcTarget(a.animator),1.f);
        if(Alive(il,a.animation)){
            auto* root=il.Invoke(getTransform,il.Invoke(il.mComponentGetGo,il.gcTarget(a.animator)));
            if(root && root!=il.gcTarget(a.bones[0].handle)){
                a.pivot=il.gcNew(root,false);
                a.home=il.ReadValue<Vector3>(getLocalPos,root);
                a.offset=a.hips-il.ReadValue<Vector3>(getPos,root);
            }
            a.rootMotion=il.ReadBool(getApplyRoot,il.gcTarget(a.animator));
            if(a.rootMotion) Set(il,setApplyRoot,a.animator,false);
            std::vector<void*> items;
            auto* parent=il.classGetMethod(il.FindClass("UnityEngine","Transform"),"get_parent",0);
            auto* node=il.Invoke(parent,il.gcTarget(a.bones[0].handle));
            while(node && items.size()<6){
                items.push_back(node);
                if(node==root) break;
                node=il.Invoke(parent,node);
            }
            std::reverse(items.begin(),items.end());
            // Parent-first, including both torso branches used by the hair colliders.
            for(int id:{0,7,8,54,9,10,11,12,13,14,15,16,17,18,1,2,3,4,5,6,19,20})
                if(auto h=a.bones[id].handle) items.push_back(il.gcTarget(h));
            a.graph.Bind(il,il.gcTarget(a.animation),il.gcTarget(a.animator),items);
        }
        if(!a.graph.Connected()){
            if(a.rootMotion) Set(il,setApplyRoot,a.animator,true);
            a.rootMotion=false;
            Free(il,a.pivot);
            Set(il,setSpeed,a.animator,0.f);
        }
        if(a.face){
            auto* model=il.gcTarget(a.face);
            auto* cls=il.FindClass("VL.FaceSystem","VLActorFaceModel");
            auto* name=cls?il.FindMethodWithParams(cls,"GetBlendShapeName",1,"Int32"):nullptr;
            int count=faceApi.FaceWeightCount(il,model);
            std::vector<std::string> names;
            for(int i=0;name && i<count;i++){
                void* args[]{&i};
                names.push_back(MotionPathToUtf8(LiveBundleMountRunner::ReadString(il.Invoke(name,model,args))));
            }
            for(auto weight:FaceBinding::Bind(clip.blendshape_names,names)){
                weight.saved=faceApi.ReadFaceWeight(il,model,weight.index);
                if(!std::isfinite(weight.saved)) continue;
                a.weights.push_back(weight);
                const auto& key=names[weight.index];
                a.sceneFace.blink |= key.starts_with("b_eye.") || key.starts_with("b_eyes.");
                a.sceneFace.mouth |= weight.mouth;
                if(weight.mouth && weight.Mapped())++a.mouthMatched;
            }
        }
        a.eyeTrack = std::any_of(clip.bones.begin(),clip.bones.end(),[&](const auto& bone) {
            const int id=bone.humanoid_id;
            return (id==21 || id==22) && a.bones[id].handle;
        });
        HoldSceneInputs(il,a);
        a.taken=true;
    }
    void Pose(IL& il,Actor& a,const Tracks::Body& body,float seconds) {
        auto& clip=body.clip;
        if(clip.bones.empty() || !Alive(il,a.bones[0].handle) || !Alive(il,a.animator)) return;
        if(!a.taken) Take(il,a,clip);
        else HoldSceneInputs(il,a);
        float frame=std::clamp(seconds*clip.fps,0.f,float(clip.total_frames-1));
        size_t index=size_t(frame), next=std::min(index+1,size_t(clip.total_frames-1));
        float fraction=frame-float(index);
        auto root=Vector3::Lerp(clip.root_positions[index],clip.root_positions[next],fraction);
        const auto indexActor=size_t(&body-tracks->bodies.data());
        auto base=Start(body.place)+basis.Rotate(tracks->offsets[indexActor]);
        auto direction=basis*Quaternion::FromEulerDegreesXYZ(0,tracks->headings[indexActor],0);
        base.y+=a.lift;
        auto goal=base+direction.Rotate(root);
        if(a.pivot){
            Set(il,setAnimatorRoot,a.animator,goal-a.offset);
            Set(il,setPos,a.pivot,goal-a.offset);
        }
        Set(il,setPos,a.bones[0].handle,goal);
        for(size_t i=0;i<clip.bones.size();i++){
            int hid=clip.bones[i].humanoid_id;
            auto h=a.bones[hid].handle;
            if(!h) continue;
            auto q=Quaternion::Slerp(clip.bone_rotations[index*clip.bone_count+i],clip.bone_rotations[next*clip.bone_count+i],fraction);
            if(clip.bones[i].head_space_eye_delta) q=a.bones[hid].saved*q;
            Set(il,hid?setLocal:setRot,h,hid?q:direction*q);
        }
        a.mouthApplied=a.mouthFailures=0;a.mouthPeak=0;
        const float lipFrame=std::clamp(frame-lipOffsetMs*.001f*clip.fps,0.f,float(clip.total_frames-1));
        if(a.face && !a.weights.empty()) if(auto* model=il.gcTarget(a.face)) for(auto& weight:a.weights){
            const float value=weight.Sample(clip,weight.mouth?lipFrame:frame,weight.mouth?lipStrength*.01f:1.f);
            const bool ok=faceApi.ApplyFaceWeight(il,model,weight.index,value);
            if(weight.mouth){
                if(!ok)++a.mouthFailures;
                else if(weight.Mapped())++a.mouthApplied;
                a.mouthPeak=std::max(a.mouthPeak,value);
            }
        }
        int n=body.place;
        bool hide=HiddenAt(meni?n:int(indexActor+1),seconds*30.f);
        Hide(il,a,hide);
        hidden+=int(hide);
        bound++;
    }
    void Camera(IL& il,float seconds) {
        CameraFrame f;
        if(!tracks->camera.Sample(seconds,f)) return;
        if(!view.camera){
            auto* source=il.Invoke(il.mCameraMain,nullptr);
            if(!source || !output.Create(il,source) || !output.SyncTargets(il) || !output.Show(il)){
                issue=output.Failure()?output.Failure():"未能启动独立出画相机";
                output.Clear(il);
                return;
            }
            auto* cam=output.Output(il);
            auto* obj=cam?il.Invoke(il.mComponentGetGo,cam):nullptr;
            auto* t=obj?il.Invoke(getTransform,obj):nullptr;
            if(!t) {issue="摄影相机未就绪";return;}
            view.camera=il.gcNew(cam,false); view.transform=il.gcNew(t,false);
            view.position=il.ReadValue<Vector3>(getPos,t);
            view.rotation=il.ReadValue<Quaternion>(getRot,t);
            view.fov=il.ReadValue<float>(getFov,cam,45.f);
            view.size=il.ReadValue<float>(getSize,cam,2.f);
            view.ortho=il.ReadBool(getOrtho,cam);
        }
        if(!Alive(il,view.camera) || !output.SyncTargets(il)) return;
        Set(il,setPos,view.transform,Start(tracks->cameraPlace)+basis.Rotate(f.position));
        Set(il,setRot,view.transform,basis*f.rotation);
        Set(il,setFov,view.camera,f.fov);
        Set(il,setOrtho,view.camera,bool(f.flags&1));
        if(f.flags&1) Set(il,setSize,view.camera,f.orthographicSize);
    }
    struct Light {void *ref,*set,*overrideSet; std::array<float,4> value; bool enabled; int channel;};
    struct Angle {void *ref,*set,*overrideSet; std::array<float,2> value; bool enabled; int channel;};
    std::vector<Light> lights;
    std::vector<Angle> angles;
    struct Lighting {
        bool fixed{}, grade{}, follow=true;
        int color=0xe0b8d6, strength=100, ambient=100;
        int GradeStrength() const {return grade?strength:0;}
        int FollowStrength() const {return follow && !fixed?ambient:0;}
        struct Lamp {int rgb=0xffffff, power=100, x=0,y=0;};
        std::array<Lamp,3> lamps{};
        std::vector<AmbientKey> keys{std::begin(meniAmbient),std::end(meniAmbient)};
        bool Load(const GakuMotion::jsonlite::Value& data,int limit=5012){
            const auto* colors=data.Find("lamps");
            const auto* frames=data.Find("keys");
            if(!colors || !colors->IsArray() || colors->Size()!=3 || !frames || !frames->IsArray() ||
                !frames->Size() || frames->Size()>256) return false;
            Lighting next;
            next.grade=data.BoolPath("grade",false);
            next.follow=data.BoolPath("follow",true);
            next.color=data.IntPath("color",0xe0b8d6);
            next.strength=data.IntPath("strength",100);
            next.ambient=data.IntPath("ambient",100);
            if(next.color<0 || next.color>0xffffff || next.strength<0 || next.strength>200 || next.ambient<0 || next.ambient>200) return false;
            next.fixed=data.BoolPath("fixed",false);
            for(int i=0;i<3;++i){
                auto& item=colors->arrayItems[i];
                auto& l=next.lamps[i];
                l={item.IntPath("rgb",-1),item.IntPath("power",-1),item.IntPath("x",0),item.IntPath("y",0)};
                if(l.rgb<0 || l.rgb>0xffffff || l.power<0 || l.power>300 || l.x<-180 || l.x>180 || l.y<-180 || l.y>180) return false;
            }
            next.keys.clear();
            for(auto& row:frames->arrayItems){
                AmbientKey k{row.IntPath("frame",-1),{row.FloatPath("r",-1),row.FloatPath("g",-1),row.FloatPath("b",-1)}};
                if(k.frame<0 || k.frame>=limit || (!next.keys.empty() && k.frame<=next.keys.back().frame)) return false;
                for(float v:k.rgb) if(!std::isfinite(v)||v<0||v>3) return false;
                next.keys.push_back(k);
            }
            *this=std::move(next);
            return true;
        }
        std::string Json() const {
            auto n=[](auto v){return std::to_string(v);};
            std::string result=fixed?R"({"fixed":true,"lamps":[)":R"({"fixed":false,"lamps":[)";
            for(auto l:lamps){
                if(result.back()!='[')result+=',';
                result+=R"({"rgb":)"+n(l.rgb)+R"(,"power":)"+n(l.power)+R"(,"x":)"+n(l.x)+R"(,"y":)"+n(l.y)+"}";
            }
            result+=R"(],"keys":[)";
            for(auto k:keys){
                if(result.back()!='[')result+=',';
                result+=R"({"frame":)"+n(k.frame)+R"(,"r":)"+n(k.rgb[0])+R"(,"g":)"+n(k.rgb[1])+R"(,"b":)"+n(k.rgb[2])+"}";
            }
            return result+R"(],"grade":)"+(grade?"true":"false")+R"(,"follow":)"+(follow?"true":"false")+
                R"(,"color":)"+n(color)+R"(,"strength":)"+n(strength)+R"(,"ambient":)"+n(ambient)+"}";
        }
    } lighting;
    bool restoreAngles{};
    void BindLight(IL& il,int owner,int background) {
        auto* vol=il.FindClass("UnityEngine.Rendering","Volume");
        auto* profile=il.FindClass("UnityEngine.Rendering","VolumeProfile");
        auto* actor=il.FindClass("VL.Rendering","VLActorParameter");
        auto mod=GetModuleHandleW(L"GameAssembly.dll");
        auto field=reinterpret_cast<void*(*)(void*,const char*)>(GetProcAddress(mod,"il2cpp_class_get_field_from_name"));
        auto read=reinterpret_cast<void(*)(void*,void*,void*)>(GetProcAddress(mod,"il2cpp_field_get_value"));
        auto cls=reinterpret_cast<void*(*)(void*)>(GetProcAddress(mod,"il2cpp_object_get_class"));
        if(!vol || !profile || !actor || !field || !read || !cls) return;
        auto* components=field(profile,"components");
        auto* get=il.classGetMethod(vol,"get_profile",0);
        auto* enabled=il.classGetMethod(vol,"get_isActiveAndEnabled",0);
        if(!components || !get) return;
        PhotographyLighting::VisitSceneComponents(il,vol,owner,[&](void* v,void*){
            if(!il.ReadBool(enabled,v)) return;
            auto* p=il.Invoke(get,v);
            void* list=nullptr;
            if(p) read(p,components,&list);
            if(!list) return;
            auto* item=il.classGetMethod(cls(list),"get_Item",1);
            int count=il.ReadValue<int>(il.classGetMethod(cls(list),"get_Count",0),list);
            for(int i=0;i<count && i<128;i++){
                void* args[]{&i}; auto* component=il.Invoke(item,list,args);
                if(!component || cls(component)!=actor) continue;
                for(auto name:{"lightColor","shadeColorMultiply","shadeColorAdditive","rimColor","mainLightAngle","rimAngle"}){
                    const std::string_view key=name;
                    void* f=field(actor,name), *value=nullptr;
                    if(f) read(component,f,&value);
                    if(!value) continue;
                    auto* c=cls(value);
                    auto* getValue=il.classGetMethod(c,"get_value",0), *set=il.classGetMethod(c,"set_value",1);
                    auto* over=il.classGetMethod(c,"get_overrideState",0), *state=il.classGetMethod(c,"set_overrideState",1);
                    if(!getValue || !set || !over || !state) continue;
                    if(key=="mainLightAngle" || key=="rimAngle"){
                        auto v=il.ReadValue<std::array<float,2>>(getValue,value,{NAN,0});
                        if(std::isfinite(v[0]) && std::isfinite(v[1]))
                            if(auto* ref=il.gcNew(value,false)) angles.push_back({ref,set,state,v,il.ReadBool(over,value),key=="rimAngle"?2:0});
                        continue;
                    }
                    auto color=il.ReadValue<std::array<float,4>>(getValue,value,{NAN,0,0,0});
                    if(!std::isfinite(color[0])) continue;
                    if(auto* ref=il.gcNew(value,false)) lights.push_back({ref,set,state,color,il.ReadBool(over,value),key=="lightColor"?0:key=="rimColor"?2:1});
                }
            }
        },background);
    }
    int beamStrength=65,shadowAngle{},shadowLength=100,shadowDensity=100,shadowHeight{};
    static std::array<float,3> BeamAt(float frame){
        struct Key{int frame;std::array<int,3> rgb;};
        static constexpr Key keys[]={
#include "ExternalBeamKeys.inl"
        };
        auto next=std::upper_bound(std::begin(keys),std::end(keys),frame,[](float f,const Key& k){return f<k.frame;});
        auto& a=next==std::begin(keys)?*next:*(next-1);
        auto& b=next==std::end(keys)?a:*next;
        float t=b.frame==a.frame?0.f:(frame-a.frame)/(b.frame-a.frame);
        std::array<float,3> color{};
        for(int i=0;i<3;i++)color[i]=std::lerp(float(a.rgb[i]),float(b.rgb[i]),t)/255.f;
        return color;
    }
    void LightFrame(IL& il,float frame,int rgb,int strength,int amount,bool fixed=false){
        if(fixed || restoreAngles){
            for(auto& angle:angles){
                auto v=angle.value;
                const auto& l=lighting.lamps[angle.channel];
                if(fixed){v[0]+=l.x;v[1]+=l.y;}
                Set(il,angle.set,angle.ref,v);
                Set(il,angle.overrideSet,angle.ref,fixed || angle.enabled);
            }
            restoreAngles=fixed;
        }
        const auto beam=meni?BeamAt(frame):std::array<float,3>{};
        if(meni){
            Global(il,"_GSFloorHeight",origin.y);
            Global(il,"_GSFloorGloss",1.f);
            Global(il,"_GSFloorShade",.7f);
            for(int i=0;i<3;i++)Global(il,i==0?"_GSRed":i==1?"_GSGreen":"_GSBlue",beam[i]);
        }
        if(!fixed && !amount && !lit) return;
        auto& keys=lighting.keys;
        auto it=std::upper_bound(keys.begin(),keys.end(),frame,[](float f,const auto& key){return f<key.frame;});
        auto& a=it==keys.begin()?*it:*(it-1);
        auto& b=it==keys.end()?a:*it;
        float t=b.frame==a.frame?0.f:(frame-a.frame)/(b.frame-a.frame);
        lit=0;
        for(auto& l:lights){
            auto color=l.value;
            const auto& lamp=lighting.lamps[l.channel];
            for(int i=0;i<3;i++){
                float tint=std::lerp(a.rgb[i],b.rgb[i],t)*std::lerp(1.f,((rgb>>(16-i*8))&255)/255.f,strength*.0046f);
                if(fixed) color[i]*=((lamp.rgb>>(16-i*8))&255)/255.f*lamp.power*.01f;
                else {
                    color[i]*=std::max(0.f,std::lerp(1.f,tint,amount*.01f));
                    color[i]+=beam[i]*beamStrength*.01f*amount*.01f*(l.channel==2?.55f:l.channel==0?.28f:.12f);
                }
            }
            if(Set(il,l.set,l.ref,color) && Set(il,l.overrideSet,l.ref,fixed || amount || l.enabled) && (fixed || amount)) lit++;
        }
    }
    void *shader{}, *setFloat{}, *setVectors{}, *vectors{};
    void Global(IL& il,const char* name,float value){
        if(!setFloat) return;
        void* args[]{il.stringNew(name),&value}; void* exc=nullptr;
        il.runtimeInvoke(setFloat,nullptr,args,&exc);
    }
    static float FootWeight(float y){
        return .65f*(1.f-std::clamp((y-.065f)/.18f,0.f,1.f));
    }
    static std::array<float,4> Project(Vector3 v,Vector3 cast,float plane,float weight){
        float y=std::clamp(v.y-plane,0.f,3.f);
        return {v.x+y*cast.x,plane,v.z+y*cast.z,weight};
    }
    void Shadows(IL& il,bool enabled,float size){
        if(!enabled || shadowDensity==0 || !vectors || !setVectors || !setFloat){
            if(contacts) Global(il,"_GakuExternalStageContactCount",0);
            contacts=0;return;
        }
        auto* array=il.gcTarget(vectors);
        auto* data=reinterpret_cast<std::array<float,4>*>(static_cast<char*>(array)+32);
        int count=0;
        const float plane=origin.y+(meni?0.f:shadowHeight*.01f);
        const auto cast=(basis*Quaternion::FromEulerDegreesXYZ(0,float(shadowAngle),0)).Rotate({.0043f*shadowLength,0,-.0039f*shadowLength});
        std::array<Actor*,60> visible{};
        int remaining=0;
        for(auto& a:actors){
            if(a.invisible || !Alive(il,a.bones[0].handle))continue;
            auto* go=il.Invoke(il.mComponentGetGo,il.gcTarget(a.bones[0].handle));
            if(!go || !il.ReadBool(activeInHierarchy,go))continue;
            if(!a.renderers.empty() && std::none_of(a.renderers.begin(),a.renderers.end(),[&](void* h){
                return il.ReadBool(il.mRendererGetEnabled,il.gcTarget(h));
            }))continue;
            visible[remaining++]=&a;
            if(remaining==60)break;
        }
        for(int k=0;remaining>0;++k,--remaining){
            auto& a=*visible[k];
            const int stop=count+(60-count)/remaining;
            auto pos=[&](int id){
                auto* h=a.bones[id].handle;
                Vector3 invalid{NAN,NAN,NAN};
                return h?il.ReadValue<Vector3>(getPos,il.gcTarget(h),invalid):invalid;
            };
            auto p=pos(0);
            if(!CameraFinite(p))continue;
            float lowest=INFINITY;
            const int soft=count++;
            for(int ankle:{5,6}) {
                auto heel=pos(ankle),toe=pos(ankle+14);
                if(!CameraFinite(heel))continue;
                if(!CameraFinite(toe))toe=heel;
                auto foot=Vector3::Lerp(heel,toe,.55f);
                float y=std::min(heel.y,toe.y)-plane;
                lowest=std::min(lowest,y);
                float weight=FootWeight(y);
                if(weight>0 && count<stop) data[count++]={foot.x,plane,foot.z,weight};
            }
            a.foot=std::isfinite(lowest)?lowest:0.f;
            float fade=std::clamp(1.f-(a.foot-.08f)/1.1f,0.f,1.f);
            data[soft]=Project(p,cast,plane,-.39f*fade);
            for(int id:{8,10,3,4,15,16,1,2,13,14,17,18,7,9,11,12,54}){
                if(count>=stop) break;
                auto joint=pos(id);
                if(!CameraFinite(joint))continue;
                float w=(id==7 || id==8 || id==54)?-.37f:id==10?.36f:id<7?.44f:.29f;
                data[count++]=Project(joint,cast,plane,w*fade);
            }
        }
        for(int i=0;i<count;i++) data[i][3]*=shadowDensity*.01f;
        void* args[]{il.stringNew("_GakuExternalStageContacts"),array}; void* exc=nullptr;
        il.runtimeInvoke(setVectors,nullptr,args,&exc);
        if(!exc) {
            Global(il,"_GakuExternalStageContactSize",size);
            Global(il,"_GakuExternalStageContactCount",float(count)); contacts=count;
        }
    }
    struct Prop {void* ref{};void* obj{};Vector3 local;Quaternion rotation;bool original{},active{},moved{};};
    std::vector<Prop> objects;
    std::vector<std::string> propNames, declaredProps;
    void ReadProps(const GakuMotion::jsonlite::Value& config){
        const auto* list=config.Find("stageProps");
        if(!list || !list->IsArray()) return;
        for(const auto& row:list->arrayItems){
            auto name=row.StringPath("object","");
            if(name.empty() || name.size()>256 || declaredProps.size()>=128) continue;
            declaredProps.push_back(name);
        }
    }
    void *getLocalPos{},*setLocalPos{},*setActive{};
    void BindProps(IL& il) {
        objects.clear();
        propNames.clear();
        if(meni) objects.resize(11);
        std::map<std::string,Prop> found;
        std::set<std::string> duplicates;
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* t=il.FindClass("UnityEngine","Transform");
        if(!go || !t) return;
        getLocalPos=il.classGetMethod(t,"get_localPosition",0);
        setLocalPos=il.classGetMethod(t,"set_localPosition",1);
        auto* active=il.classGetMethod(go,"get_activeSelf",0);
        setActive=il.classGetMethod(go,"SetActive",1);
        constexpr const wchar_t* names[]{L"pfb_chr_prop1205_00",L"pfb_chr_prop1205_01",L"pfb_chr_prop1205_02",L"pfb_chr_prop1205_03",
            L"pfb_chr_prop1500_00",L"pfb_chr_prop1500_01",L"pfb_chr_prop1500_02",L"pfb_chr_prop1548_00",L"pfb_chr_prop1548_01",
            L"pfb_toon_prop1108_00",L"pfb_toon_prop1108_00_B"};
        PhotographyLighting::VisitSceneComponents(il,t,scene,[&](void* transform,void* obj){
            auto name=LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,obj));
            Prop* target=nullptr;
            if(meni){
                if(!name.starts_with(L"StageProp_")) return;
                for(int i=0;i<11;i++) if(name.substr(10)==names[i] && !objects[i].ref) target=&objects[i];
            }else{
                auto key=MotionPathToUtf8(name);
                if(!key.starts_with("StageProp_") && !key.starts_with("pfb_chr_prop") && !key.starts_with("pfb_toon_prop") &&
                   std::find(declaredProps.begin(),declaredProps.end(),key)==declaredProps.end()) return;
                if(found.contains(key)){duplicates.insert(key);return;}
                if(found.size()>=128 || key.size()>256) return;
                target=&found[key];
            }
            if(!target) return;
            auto& o=*target;
            o.ref=il.gcNew(transform,false); o.obj=il.gcNew(obj,false);
            o.local=il.ReadValue<Vector3>(getLocalPos,transform);
            o.rotation=il.ReadValue<Quaternion>(getLocal,transform);
            o.original=o.active=il.ReadBool(active,obj);
        });
        for(auto& [key,o]:found){
            if(duplicates.contains(key)||!o.obj||!o.ref){Free(il,o.obj);Free(il,o.ref);continue;}
            propNames.push_back(key);objects.push_back(o);
        }
    }
    struct Interval { int first,last,place{}; };
    using Visibility=std::vector<Interval>;
    inline static const Visibility defaultVisibility{{1353,1700},{1000,1730},{3368,3451}};
    Visibility visibility=defaultVisibility, previewVisibility;
    std::vector<Cue> cues=meniDefaults, previewCues;
    bool previewing=false;
    void ResetLighting(){
        lighting=Lighting{};
        if(!example)lighting.keys={{0,{1,1,1}}};
    }
    void ResetTimeline(){
        cues=example?meniDefaults:std::vector<Cue>{};
        visibility=example?defaultVisibility:Visibility{};
        previewing=false;
    }
    void Configure(bool isMeni,float duration){
        beamStrength=65;shadowAngle=shadowHeight=0;shadowLength=shadowDensity=100;
        manualCast=false;lipOffsetMs=0;lipStrength=100;
        example=isMeni;
        customDuration=0;
        declaredProps.clear();
        propNames.clear();
        SetDuration(duration);
        ResetTimeline();
        ResetLighting();
        first=second=props=true;ground=false;
    }
    float RequiredSeconds() const {
        int last=0;
        for(auto& c:cues) last=std::max(last,c.last);
        for(auto& w:visibility) last=std::max(last,w.last);
        if(previewing){
            for(auto& c:previewCues) last=std::max(last,c.last);
            for(auto& w:previewVisibility) last=std::max(last,w.last);
        }
        if(lighting.keys.back().frame>0) last=std::max(last,lighting.keys.back().frame+1);
        return last/30.f;
    }
    bool HiddenAt(int place,float frame) const {
        const auto& windows=previewing?previewVisibility:visibility;
        auto within=[&](Interval w){return frame>=w.first && frame<w.last;};
        if(!example) return std::any_of(windows.begin(),windows.end(),[&](auto w){return w.place==place&&within(w);});
        if(windows.size()!=3 || (place!=7 && place!=8 && place!=10)) return false;
        return (first && within(windows[place==10?1:0])) || (second && within(windows[2]));
    }
    bool EditTimeline(const GakuMotion::jsonlite::Value& data){
        if(data.BoolPath("cancel",false)){ previewing=false; return true; }
        if(data.BoolPath("reset",false)){
            ResetTimeline(); return true;
        }
        auto windows=visibility;
        if(auto list=data.Find("visibility")){
            if(!list->IsArray() || list->Size()>256 || (example&&list->Size()!=3)) return false;
            windows.resize(list->Size());
            for(size_t i=0;i<windows.size();++i){
                const auto& row=list->arrayItems[i];
                auto& w=windows[i];
                w={row.IntPath("first",-1),row.IntPath("last",-1),row.IntPath("place",0)};
                if(!example){
                    if(w.place<1||w.place>60)return false;
                    for(size_t j=0;j<i;++j) if(windows[j].place==w.place && w.first<windows[j].last && w.last>windows[j].first) return false;
                }
                if(w.first<0 || w.last>frameLimit || w.first>=w.last) return false;
            }
        }
        const bool preview=data.BoolPath("preview",false);
        auto rows=data.Find("cues");
        if(!rows || !SetCues(*rows,preview)) return false;
        (preview?previewVisibility:visibility)=windows;
        previewing=preview;
        return true;
    }
    std::string CueJson() const {
        std::string result="{\"cues\":[";
        for(auto& c:(previewing?previewCues:cues)) {
            if(result.back()!='[') result+=',';
            auto num=[](auto x){return std::to_string(x);};
            result+="{\"prop\":"+num(c.prop)+",\"place\":"+num(c.place)+",\"first\":"+num(c.first)+
                ",\"last\":"+num(c.last)+",\"left\":"+(c.left?"true":"false")+
                ",\"hideAfter\":"+(c.hideAfter?"true":"false")+",\"anchor\":"+num(int(c.anchor))+
                R"(,"movement":)"+num(int(c.movement))+R"(,"bone":)"+num(c.bone)+
                R"(,"blendFrames":)"+num(c.blendFrames)+R"(,"arcHeight":)"+num(c.arcHeight)+
                R"(,"ex":)"+num(c.endPosition.x)+R"(,"ey":)"+num(c.endPosition.y)+R"(,"ez":)"+num(c.endPosition.z)+
                R"(,"erx":)"+num(c.endRotation.x)+R"(,"ery":)"+num(c.endRotation.y)+R"(,"erz":)"+num(c.endRotation.z)+
                ",\"throwing\":"+(c.movement==Movement::GripThrow?"true":"false")+
                ",\"x\":"+num(c.position.x)+",\"y\":"+num(c.position.y)+",\"z\":"+num(c.position.z)+
                ",\"rx\":"+num(c.rotation.x)+",\"ry\":"+num(c.rotation.y)+",\"rz\":"+num(c.rotation.z)+"}";
        }
        result+=R"(],"visibility":[)";
        for(auto w:(previewing?previewVisibility:visibility)){
            if(result.back()!='[') result+=',';
            result+=R"({"first":)"+std::to_string(w.first)+R"(,"last":)"+std::to_string(w.last)+R"(,"place":)"+std::to_string(w.place)+"}";
        }
        return result+(previewing?R"(],"preview":true})":R"(],"preview":false})");
    }
    bool SetCues(const GakuMotion::jsonlite::Value& data,bool preview=false) {
        if(!data.IsArray() || data.arrayItems.size()>128) return false;
        std::vector<Cue> next;
        for(auto& row:data.arrayItems){
            Cue c;
            c.first=row.IntPath("first",-1);c.last=row.IntPath("last",-1);
            c.prop=row.IntPath("prop",0);c.place=row.IntPath("place",0);
            c.left=row.BoolPath("left",false);c.hideAfter=row.BoolPath("hideAfter",false);
            const int mode=row.IntPath("anchor",0);
            if(c.first<0 || c.last>frameLimit || c.first>=c.last || c.prop<1 || c.prop>(example?11:int(propNames.size())) ||
                c.place<1 || c.place>(example?10:60) || mode<0 || mode>4) return false;
            c.anchor=Anchor(mode);
            const auto movement=row.IntPath("movement",row.BoolPath("throwing",false)?5:0);
            c.bone=row.IntPath("bone",-1);
            c.blendFrames=row.IntPath("blendFrames",10);
            c.arcHeight=row.FloatPath("arcHeight",.5f);
            if((!example && movement>=5) || movement<0 || movement>6 || (movement>=4 && mode!=0) || c.bone<-1 || c.bone>=55 ||
                c.blendFrames<1 || c.blendFrames>std::max(frameLimit,10) || !std::isfinite(c.arcHeight)) return false;
            c.movement=Movement(movement);
            c.position={row.FloatPath("x",0),row.FloatPath("y",0),row.FloatPath("z",0)};
            c.rotation={row.FloatPath("rx",0),row.FloatPath("ry",0),row.FloatPath("rz",0)};
            c.endPosition={row.FloatPath("ex",c.position.x),row.FloatPath("ey",c.position.y),row.FloatPath("ez",c.position.z)};
            c.endRotation={row.FloatPath("erx",c.rotation.x),row.FloatPath("ery",c.rotation.y),row.FloatPath("erz",c.rotation.z)};
            if(!CameraFinite(c.position) || !CameraFinite(c.rotation) || !CameraFinite(c.endPosition) || !CameraFinite(c.endRotation)) return false;
            if(std::any_of(next.begin(),next.end(),[&](auto& other){
                return other.prop==c.prop && c.first<other.last && c.last>other.first;
            })) return false;
            next.push_back(c);
        }
        (preview?previewCues:cues)=std::move(next);
        return true;
    }
    static Cue SampleCue(Cue c,float frame){
        if(c.movement==Movement::Linear || c.movement==Movement::Smooth || c.movement==Movement::Throw){
            float t=std::clamp((frame-c.first)/std::max(1,c.last-c.first-1),0.f,1.f);
            if(c.movement==Movement::Smooth) t=t*t*(3-2*t);
            c.position=Vector3::Lerp(c.position,c.endPosition,t);
            c.rotation=Vector3::Lerp(c.rotation,c.endRotation,t);
            if(c.movement==Movement::Throw) c.position.y+=4*c.arcHeight*t*(1-t);
        }
        return c;
    }
    bool Grip(IL& il,const Cue& cue,float f,Vector3& pos,Quaternion& rot){
        size_t j=size_t(cue.place-1);
        if(meni){
            if(!tracks) return false;
            for(j=0;j<tracks->bodies.size();j++) if(tracks->bodies[j].place==cue.place) break;
            if(j>=tracks->bodies.size()) return false;
        }
        const auto who=ActorIndex(j);
        if(who>=actors.size() || (meni&&!actors[who].taken)) return false;
        auto& a=actors[who];
        const bool source=cue.movement==Movement::SourceAttachment;
        auto h=a.bones[!source && cue.bone>=0?cue.bone:(cue.left?17:18)].handle;
        if(!Alive(il,h)) return false;
        pos=il.ReadValue<Vector3>(getPos,il.gcTarget(h));
        rot=il.ReadValue<Quaternion>(getRot,il.gcTarget(h));
        if(source){
            const auto& keys=tracks->bodies[j].hands[cue.left?0:1];
            if(keys.empty()) return false;
            const auto key=source_vmd::Sample(keys,f);
            constexpr float scale=.07795f;
            pos=pos+rot.Rotate({-key.position.x*scale,key.position.y*scale,-key.position.z*scale});
            const auto& q=key.rotation;
            rot=(rot*Quaternion{-q.x,q.y,-q.z,q.w}).Normalized();
        } else if(cue.bone<0){
            auto mid=a.bones[cue.left?28:43].handle;
            if(Alive(il,mid)) pos=Vector3::Lerp(pos,il.ReadValue<Vector3>(getPos,il.gcTarget(mid)),.65f);
            if(meni && cue.prop==1 && Alive(il,a.bones[17].handle)) pos=Vector3::Lerp(pos,il.ReadValue<Vector3>(getPos,il.gcTarget(a.bones[17].handle)),.5f);
            if(meni && cue.prop>=10) rot=basis*Quaternion::FromEulerDegreesXYZ(-90,0,0);
        }
        pos=pos+rot.Rotate(cue.position);
        return true;
    }
    void Props(IL& il,float f,bool enabled){
        const auto& list=previewing?previewCues:cues;
        propCount=0;
        for(int i=0;i<int(objects.size());i++){
            auto& o=objects[i];
            if(!o.ref) continue;
            if(!meni && !o.moved && o.active==o.original && (!enabled || list.empty()))continue;
            bool visible=o.original,moved=false;
            if(enabled && (!meni || tracks)) for(auto& segment:list) {
                if(segment.prop!=i+1 || f<segment.first) continue;
                const auto cue=SampleCue(segment,f);
                if(f>=cue.last){ if(cue.hideAfter) visible=false; continue; }
                Vector3 pos; Quaternion rot;
                if(cue.anchor==Anchor::Hidden){visible=false;break;}
                if(cue.anchor==Anchor::Stage){
                    pos=origin+basis.Rotate(cue.position);
                    rot=basis;
                } else if(cue.anchor==Anchor::Camera || cue.anchor==Anchor::CameraToStage){
                    CameraFrame cam;
                    if(!tracks || !tracks->camera.Sample(cue.anchor==Anchor::Camera?f/30.f:cue.first/30.f,cam)) continue;
                    auto offset=cue.position;
                    auto scale=offset.z*std::tan(cam.fov*.00872664626f);
                    offset.x*=scale; offset.y*=scale;
                    rot=basis*cam.rotation;
                    pos=Start(tracks->cameraPlace)+basis.Rotate(cam.position)+rot.Rotate(offset);
                } else if(cue.movement==Movement::GripThrow){
                    float flight=std::clamp((f-cue.first)*48.f/std::max(1,cue.last-cue.first),0.f,47.f);
                    int k=int(flight);
                    auto v=Vector3::Lerp(meniDogThrow[k].offset,meniDogThrow[std::min(47,k+1)].offset,flight-std::floor(flight));
                    pos=origin+Quaternion::FromEulerDegreesXYZ(0,180,0).Rotate(basis.Rotate(v));
                    rot=basis;
                    pos=pos+basis.Rotate(cue.position);
                } else if(!Grip(il,cue,f,pos,rot)) continue;
                rot=rot*Quaternion::FromEulerDegreesXYZ(cue.rotation.x,cue.rotation.y,cue.rotation.z);
                if(cue.movement==Movement::Handoff && f<cue.first+cue.blendFrames){
                    for(auto& before:list) if(before.prop==cue.prop && before.last==cue.first && before.anchor==Anchor::Grip){
                        Vector3 start; Quaternion q;
                        const auto prior=SampleCue(before,before.last-1.f);
                        if(Grip(il,prior,f,start,q)){
                            float t=std::clamp((f-cue.first)/std::max(1,std::min(cue.blendFrames,cue.last-cue.first)-1),0.f,1.f);
                            q=q*Quaternion::FromEulerDegreesXYZ(prior.rotation.x,prior.rotation.y,prior.rotation.z);
                            pos=Vector3::Lerp(start,pos,t);
                            rot=Quaternion::Slerp(q,rot,t);
                        }
                        break;
                    }
                }
                visible=true; moved=true;
                Set(il,setPos,o.ref,pos);
                Set(il,setRot,o.ref,rot);
                propCount++;
                break;
            }
            if(!moved && o.moved){Set(il,setLocalPos,o.ref,o.local);Set(il,setLocal,o.ref,o.rotation);}
            if(visible!=o.active) Set(il,setActive,o.obj,visible);
            o.active=visible;o.moved=moved;
        }
    }
    struct Director { void* ref{}; double duration{}; };
    std::vector<Director> directors;
    void *setTime{},*evaluate{};
    float directorDuration{};
    void Bind(IL& il,int stage,int owner,int bg,bool isMeni,void* primary) {
        scene=stage; meni=isMeni;
        photography=owner; backdrop=bg;
        runtime={};
        runtime.Resolve(il);
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* t=il.FindClass("UnityEngine","Transform");
        auto* cam=il.FindClass("UnityEngine","Camera");
        auto* obj=il.FindClass("UnityEngine","Object");
        if(!go || !t || !cam || !obj){issue="无法解析 Unity 场景接口";return;}
        alive=il.FindMethodWithParams(obj,"op_Implicit",1,"UnityEngine.Object");
        getTransform=il.classGetMethod(go,"get_transform",0);
        getLocalPos=il.classGetMethod(t,"get_localPosition",0);
        setLocalPos=il.classGetMethod(t,"set_localPosition",1);
        getLocal=il.classGetMethod(t,"get_localRotation",0);
        setLocal=il.classGetMethod(t,"set_localRotation",1);
        getPos=il.classGetMethod(t,"get_position",0); setPos=il.classGetMethod(t,"set_position",1);
        getRot=il.classGetMethod(t,"get_rotation",0); setRot=il.classGetMethod(t,"set_rotation",1);
        getFov=il.classGetMethod(cam,"get_fieldOfView",0);setFov=il.classGetMethod(cam,"set_fieldOfView",1);
        getSize=il.classGetMethod(cam,"get_orthographicSize",0);setSize=il.classGetMethod(cam,"set_orthographicSize",1);
        getOrtho=il.classGetMethod(cam,"get_orthographic",0);setOrtho=il.classGetMethod(cam,"set_orthographic",1);
        BindActors(il,owner,primary);
        BindLight(il,owner,bg); BindProps(il);
        if(meni){
            suppressCostumeShadow=true;
            costumeShadow.Bind(il,owner,bg);
        }
        if(meni || !reflections.targets.empty()){
            shader=il.FindClass("UnityEngine","Shader");
            auto* vector=il.FindClass("UnityEngine","Vector4");
            if(shader && vector && il.arrayNew) {
                setFloat=il.FindMethodWithParams(shader,"SetGlobalFloat",2,"String","Single");
                setVectors=il.FindMethodWithParams(shader,"SetGlobalVectorArray",2,"String","Vector4[]");
                if(auto* array=il.arrayNew(vector,60)) vectors=il.gcNew(array,false);
            }
        }
        if(tracks && tracks->director) {
            auto* cls=il.FindClass("UnityEngine.Playables","PlayableDirector");
            if(cls){
                auto* pause=il.classGetMethod(cls,"Pause",0);
                setTime=il.classGetMethod(cls,"set_time",1);
                evaluate=il.classGetMethod(cls,"Evaluate",0);
                auto* length=il.classGetMethod(cls,"get_duration",0);
                PhotographyLighting::VisitSceneComponents(il,cls,scene,[&](void* d,void* go){
                    if(!tracks->directorName.empty() && MotionPathToUtf8(LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,go)))!=tracks->directorName) return;
                    double duration=il.ReadValue<double>(length,d);
                    if(!std::isfinite(duration) || duration<=0 || duration>86400 || !setTime || !evaluate) return;
                    if(!il.InvokeSetter(pause,d,nullptr)) return;
                    if(auto* ref=il.gcNew(d,false)){
                        directors.push_back({ref,duration});
                        directorDuration=std::max(directorDuration,float(duration));
                    }
                });
            }
            if(directors.empty()) issue="未找到清单指定的场景时间轴";
        }
        changed=true;
    }
    void Tick(IL& il,float seconds,bool playing,bool follow,bool occupied,bool freeCamera,
        const std::array<int,4>& placement,Vector3 anchor,int color,int strength,bool shadows,float size) {
        if(!scene) return;
        if(meni) origin=anchor+Vector3{placement[0]*.01f,placement[1]*.01f,placement[2]*.01f};
        else origin=(tracks && tracks->absolute)?Vector3{}:actorOrigin;
        if(tracks) origin=origin+tracks->anchorOffset;
        basis=Quaternion::FromEulerDegreesXYZ(0,(meni?180.f+placement[3]:0.f)+(tracks?tracks->yaw:0.f),0);
        if(changed){
            // Unity destroys the weight component at end of frame. Don't
            // mistake a retiring binding for one owned by the next track.
            const bool waitForRelease=tracks && std::any_of(actors.begin(),actors.end(),
                [](auto& actor){return actor.graph.Connected();});
            ReleasePose(il);
            if(waitForRelease) return;
            if(tracks && !tracks->wav.empty() && !audio.Open(tracks->wav)) issue="无法播放包内 WAV，请检查音频编码";
            changed=false;seek=true;
        }
        if(freeCamera && view.camera) ReleaseCamera(il);
        if(tracks && !follow && occupied && (!tracks->bodies.empty() || !tracks->camera.frames.empty())){
            ReleasePose(il);tracks.reset();
            issue="其他插件已控制人物或相机，已释放整套演出。停止其接管后可重新载入。";
        }
        if(tracks && !follow && issue.empty()){
            if(forces.Active()) forces.Tick(il);
            else forces.Begin(il,photography,backdrop,scene,alive,actors,tracks->bodies,tracks->sceneForces,
                [&](size_t index){return SlotFor(index);});
            hidden=bound=0;
            for(size_t i=0;i<tracks->bodies.size();i++){
                const auto who=ActorIndex(i);
                if(who>=actors.size())continue;
                auto& a=actors[who];
                Pose(il,a,tracks->bodies[i],seconds);
                if(!a.taken || !Alive(il,a.controller) || !Alive(il,a.bones[0].handle)){
                    continue;
                }
                auto p=il.ReadValue<Vector3>(getPos,il.gcTarget(a.bones[0].handle));
                auto delta=p-a.previous;
                bool jump=seek || !a.positioned || delta.x*delta.x+delta.y*delta.y+delta.z*delta.z>.25f;
                auto* controller=il.gcTarget(a.controller);
                if(jump) ResetSkin(il,a);
                auto h=a.bones[10].handle;
                auto head=h?il.ReadValue<Quaternion>(getRot,il.gcTarget(h)):Quaternion{};
                if(playing || jump) for(auto& hair:a.hair)
                    hair.sample=il.ReadValue<Quaternion>(getLocal,il.gcTarget(hair.handle));
                auto sample=[&](void* ref){return ref?il.ReadValue<Vector3>(getPos,il.gcTarget(ref)):Vector3{};};
                auto norm=[](Vector3 d){return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);};
                const auto headPos=sample(h);
                for(int pass=0;pass<(jump && a.graph.Connected()?StageActorRuntime::settleSteps:1);pass++){
                const auto pivotPos=sample(a.pivot);
                if(a.graph.Step(il,seconds,playing,jump)){
                    float diff=0;
                    for(auto& hair:a.hair){
                        auto now=il.ReadValue<Quaternion>(getLocal,il.gcTarget(hair.handle));
                        diff=std::max(diff,1.f-std::abs(Quaternion::Dot(now,hair.sample)));
                    }
                    if(diff>1.e-7f) ++a.hairSteps;
                    a.hairAngle=114.59156f*std::acos(std::clamp(1.f-diff,0.f,1.f));
                    const auto actual=sample(a.bones[0].handle);
                    a.headError=norm(headPos-sample(h));
                    a.pivotError=norm(pivotPos-sample(a.pivot));
                    a.err=p-actual; a.ctrlErr=pivotPos-sample(a.pivot);
                    if(h) a.graph.Measure(head,il.ReadValue<Quaternion>(getRot,il.gcTarget(h)),p-actual);
                    if(a.pivot && norm(actual-p)>.0001f && a.pivotError<.001f) a.offset=actual-sample(a.pivot);
                    if(jump && !pass) ResetSkin(il,a);
                    const auto savedBound=bound, savedHidden=hidden;
                    Pose(il,a,tracks->bodies[i],seconds);
                    bound=savedBound;hidden=savedHidden;
                }
                }
                if(jump) runtime.RefreshAO(il,controller);
                a.previous=p;
                a.positioned=true;
            }
            if(!freeCamera) Camera(il,seconds);
            if(audio.Ready() && issue.empty()){
                audio.Volume(gain*.01f);
                if(seek || std::abs(audio.Position()-seconds)>.12) audio.Seek(seconds);
                audio.Playing(playing);
            }
            seek=false;
        }
        if(!bound || follow || !issue.empty()) forces.End(il);
        for(auto& d:directors) if(Alive(il,d.ref)){
            double time=std::min(double(seconds),d.duration);
            if(!Set(il,setTime,d.ref,time) || !il.InvokeSetter(evaluate,il.gcTarget(d.ref),nullptr)) issue="场景时间轴采样失败";
        }
        if(!meni) ApplyGeneral(il,seconds);
        if(meni){
            Props(il,seconds*30.f,props && !follow);
            LightFrame(il,seconds*30.f,color,strength,lighting.FollowStrength(),lighting.fixed);
            costumeShadow.Apply(il,suppressCostumeShadow && tracks && !follow && bound && issue.empty());
        }
        Shadows(il,shadows && (meni || reflections.needsShadows),size);
    }
    void ApplyGeneral(IL& il,float seconds){
        if(!scene || meni)return;
        hidden=0;
        std::array<bool,60> mask{};
        const auto frame=seconds*30.f;
        for(const auto& w:(previewing?previewVisibility:visibility))
            if(w.place>0 && w.place<=60 && frame>=w.first && frame<w.last)mask[w.place-1]=true;
        for(size_t i=0;i<actors.size() && i<mask.size();++i){
            const auto slot=SlotFor(i);
            const bool hide=slot<mask.size() && mask[slot];
            Hide(il,actors[i],hide);
            hidden+=int(hide);
        }
        Props(il,seconds*30.f,props);
        if(lighting.fixed || lit || restoreAngles || lighting.GradeStrength() || lighting.keys.size()>1 ||
           lighting.keys.front().rgb!=std::array<float,3>{1,1,1})
            LightFrame(il,seconds*30.f,lighting.color,lighting.GradeStrength(),lighting.FollowStrength(),lighting.fixed);
    }
    std::string Status(bool shadows,float size) const {
        auto num=[](auto n){return std::to_string(n);};
        auto json=ExternalPackages::JsonString;
        std::string rig="[";
        for(size_t i=0;i<actors.size();++i){
            const auto& a=actors[i];
            if(i) rig+=',';
            const auto slot=SlotFor(i);
            rig+=R"({"id":)"+num(a.id)+R"(,"label":)"+json(a.label)+R"(,"slot":)"+num(slot<10?int(slot):-1)+
                R"(,"mouthMatched":)"+num(a.mouthMatched)+R"(,"mouthApplied":)"+num(a.mouthApplied)+
                R"(,"mouthFailures":)"+num(a.mouthFailures)+R"(,"mouthPeak":)"+num(a.mouthPeak)+R"(,"rootMotion":)"+num(a.rootMotion)+R"(,"err":[)"+num(a.err.x)+","+num(a.err.y)+","+num(a.err.z)+","+num(a.ctrlErr.x)+","+num(a.ctrlErr.y)+","+num(a.ctrlErr.z)+"]"+R"(,"taken":)"+num(a.taken)+R"(,"lift":)"+num(a.lift)+R"(,"grounded":)"+num(a.grounded)+R"(,"foot":)"+num(a.foot)+
                R"(,"chains":)"+num(a.skirt.chainCount)+R"(,"adjusted":0)"+
                R"(,"peak":0,"leg":)"+num(a.skirt.legLength)+R"(,"resets":)"+num(a.resets)+R"(,"headPos":)"+num(a.headError)+R"(,"pivot":)"+num(a.pivotError)+R"(,"hair":{"samples":)"+num(a.hair.size())+R"(,"hash":)"+num(a.hairHash)+R"(,"steps":)"+num(a.hairSteps)+R"(,"angle":)"+num(a.hairAngle)+"}"+R"(,"graph":)"+a.graph.Status(a.headError)+R"(,"physicsDriver":)"+json(a.graph.Connected()?"stage":a.taken?"unavailable":"idle")+"}";
        }
        std::array<int,10> hands{};
        if(tracks) for(auto& body:tracks->bodies) if(body.place>=1 && body.place<=10)
            hands[body.place-1]=(!body.hands[0].empty()?1:0)|(!body.hands[1].empty()?2:0);
        std::string available="[";
        for(auto mask:hands){
            if(available.size()>1) available+=',';
            available+=num(mask);
        }
        std::string names="[";
        for(auto& name:propNames){
            if(names.size()>1) names+=',';
            names+=json(name);
        }
        std::string lengths="[";
        if(tracks) for(auto& body:tracks->bodies){
            if(lengths.size()>1) lengths+=',';
            lengths+=num(body.clip.bones.empty()?0.f:body.clip.duration_seconds);
        }
        std::string motions="[";
        if(tracks) for(auto& path:tracks->motionFiles) {
            if(motions.size()>1) motions+=',';
            motions+=json(path);
        }
        return R"({"manualCast":)"+num(manualCast)+R"(,"lipOffsetMs":)"+num(lipOffsetMs)+
            R"(,"beamStrength":)"+num(beamStrength)+
            R"(,"shadowLength":)"+num(shadowLength)+
            R"(,"shadowAngle":)"+num(shadowAngle)+
            R"(,"shadowHeight":)"+num(shadowHeight)+
            R"(,"shadowDensity":)"+num(shadowDensity)+
            R"(,"suppressCostumeShadow":)"+num(suppressCostumeShadow)+
            R"(,"lipStrength":)"+num(lipStrength)+R"(,"propNames":)"+names+R"(],"frameLimit":)"+num(frameLimit)+R"(,"lightCount":)"+num(lights.size())+R"(,"attachments":)"+available+R"(],"motionSeconds":)"+lengths+R"(],"cameraSeconds":)"+
            num(tracks && !tracks->camera.frames.empty()?float(tracks->camera.frames.size())/tracks->camera.fps:0.f)+
            R"(,"audioSeconds":)"+num(tracks?tracks->audioSeconds:0.f)+R"(,"directorSeconds":)"+num(directorDuration)+
            R"(,"aoRefreshes":)"+num(runtime.aoRefreshes)+",\"costumeShadow\":"+costumeShadow.Status()+",\"forces\":"+forces.Status()+",\"autoLayout\":"+num(tracks && tracks->autoLayout)+",\"rig\":"+rig+"],\"actorWrites\":"+num(actorWrites)+",\"motions\":"+motions+"],\"camera\":"+json(tracks?tracks->cameraFile:"")+
            ",\"audio\":"+json(tracks?tracks->audioFile:"")+",\"actors\":"+num(actors.size())+
            ",\"bound\":"+num(bound)+",\"cameraActive\":"+num(view.camera!=nullptr)+",\"audioReady\":"+num(audio.Ready())+
            ",\"directors\":"+num(directors.size())+",\"issue\":"+json(issue)+",\"height\":"+num(height)+
            ",\"gain\":"+num(gain)+",\"ambient\":"+num(lighting.ambient)+",\"lit\":"+num(lit)+",\"ground\":"+num(ground)+
            ",\"shadows\":"+num(shadows)+",\"size\":"+num(size)+",\"contacts\":"+num(contacts)+
            ",\"first\":"+num(first)+",\"second\":"+num(second)+",\"props\":"+num(props)+
            ",\"hidden\":"+num(hidden)+",\"propCount\":"+num(propCount)+"}";
    }
    void Reset(IL& il){
        if(!scene) return;
        reflections.Clear(il);
        actorWrites=0;
        ReleasePose(il);
        Props(il,0,false);
        LightFrame(il,0,0,0,0);
        if(meni)costumeShadow.Clear(il);
        Shadows(il,false,1);
        for(auto& d:directors) Free(il,d.ref);
        directors.clear();directorDuration=0;
        for(auto& l:lights) Free(il,l.ref);
        lights.clear();
        for(auto& a:angles) Free(il,a.ref);
        angles.clear();
        for(auto& o:objects){Free(il,o.ref);Free(il,o.obj);o={};}
        for(auto& a:actors){
            for(auto& hair:a.hair) Free(il,hair.handle);
            a.skirt={};
            Free(il,a.animation);Free(il,a.controller);Free(il,a.animator);Free(il,a.face);
            for(auto& b:a.bones) Free(il,b.handle);
            for(auto& h:a.renderers) Free(il,h);
        }
        actors.clear();Free(il,vectors);
        scene=0; origin=actorOrigin={}; height=0; lit=0; issue.clear();
    }
};
}

