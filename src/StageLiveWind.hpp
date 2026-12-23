#pragma once
#include "ExternalSceneForces.hpp"
#include "StageWindClock.hpp"
#include "StagePhysics.hpp"
#include "StageActorWind.hpp"
#include "StageShotPhysicsPolicy.hpp"

namespace GakuStage::external {
// Sample once per timeline pose. All players share the same wind at that pose.
struct LiveWind {
    using IL = UnityIl2CppBridge;
    using Sample = EnvironmentalChannels::Sample;
    SceneForces layout;
    struct Source {
        void* pin; int layer;
        std::vector<StageWindClock::Span> windows;
    };
    unsigned windowBindings{}, outsideWindows{};
    // Resolve actual control targets once. Names and output ordering are not stable.
    void BindWindows(IL& il,void* director,void* timeline,void* getAsset,void* getCount,void* getTrack) {
        auto& r=layout.reflect;
        if(sources.empty() || !director || !getAsset || !getCount || !getTrack || !r.objectClass ||
           !r.getField || !r.typeCode || !il.objectUnbox || !il.arrayLength) return;
        auto* asset=il.Invoke(getAsset,director);
        if(!asset || r.objectClass(asset)!=timeline) return;
        auto* type=il.FindClass("UnityEngine.Timeline","ControlPlayableAsset");
        auto* trackType=il.FindClass("UnityEngine.Timeline","TrackAsset");
        auto* clipType=il.FindClass("UnityEngine.Timeline","TimelineClip");
        auto* component=il.FindClass("UnityEngine","Component");
        auto* go=il.FindClass("UnityEngine","GameObject");
        auto* tr=il.FindClass("UnityEngine","Transform");
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        if(!module || !type || !trackType || !clipType || !component || !go || !tr) return;
        auto box=reinterpret_cast<void*(*)(void*,void*)>(GetProcAddress(module,"il2cpp_field_get_value_object"));
        auto returns=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_method_get_return_type"));
        auto* field=r.getField(type,"sourceGameObject");
        auto* clips=il.classGetMethod(trackType,"get_clips",0);
        auto* mute=il.classGetMethod(trackType,"get_mutedInHierarchy",0);
        auto* playable=il.classGetMethod(clipType,"get_asset",0);
        auto* start=il.classGetMethod(clipType,"get_start",0);
        auto* duration=il.classGetMethod(clipType,"get_duration",0);
        auto* getTransform=il.classGetMethod(component,"get_transform",0);
        auto* root=il.classGetMethod(go,"get_transform",0);
        auto* child=il.classGetMethod(tr,"IsChildOf",1);
        if(!field || !box || !returns || !clips || !returns(clips) || r.typeCode(returns(clips))!=0x1d ||
           !mute || !playable || !start || !duration || !root || !child || !getTransform) return;
        const int count=il.ReadValue<int>(getCount,asset);
        if(count<=0 || count>512) return;
        for(int i=0;i<count;++i){
            void* args[]{&i};
            auto* track=il.Invoke(getTrack,asset,args);
            if(!track || il.ReadBool(mute,track)) continue;
            auto* array=il.Invoke(clips,track);
            const auto n=array?il.arrayLength(array):0;
            if(!n || n>4096) continue;
            auto* pin=il.gcNew(array,true);
            if(!pin) continue;
            auto* data=static_cast<char*>(il.gcTarget(pin));
            for(size_t j=0;data && j<n;++j){
                auto* clip=reinterpret_cast<void**>(data+32)[j];
                if(!clip || r.objectClass(clip)!=clipType) continue;
                auto* control=il.Invoke(playable,clip);
                if(!control || r.objectClass(control)!=type) continue;
                auto* ref=box(field,control);
                if(!ref || !r.objectClass(ref)) continue;
                auto* resolve=il.classGetMethod(r.objectClass(ref),"Resolve",1);
                void* resolver[]{director};
                auto* target=resolve?il.Invoke(resolve,il.objectUnbox(ref),resolver):nullptr;
                if(!target || r.objectClass(target)!=go || !layout.Alive(il,target)) continue;
                auto* parent=il.Invoke(root,target);
                const double t=il.ReadValue<double>(start,clip,NAN);
                const double end=t+il.ReadValue<double>(duration,clip,NAN);
                if(!parent || !std::isfinite(t) || !std::isfinite(end) || end<=t) continue;
                void* test[]{parent};
                for(auto& s:sources){
                    auto* source=il.gcTarget(s.pin);
                    auto* node=source?il.Invoke(getTransform,source):nullptr;
                    if(node && (node==parent || il.ReadValue<bool>(child,node,false,test))){
                        s.windows.push_back({t,end});
                        ++windowBindings;
                    }
                }
            }
            il.gcFree(pin);
        }
    }
    std::vector<Source> sources;
    void *active{}, *typeField{}, *weight{}, *priority{}, *lateUpdate{};
    bool muted{};
    StageActorWind actorWind;
    unsigned nativeSamples{}, blendedSamples{}, missingSamples{};
    Sample incoming{}, lastSample{};
    std::array<void*,14> channels{};
    unsigned layers{}, activeCount{}, managers{};
    float wave{}, steady{}, randomPower{};
    bool enabled{};
    StagePhysics settings;
    StagePhysicsLink physics;
    void *jobClass{},*manageClass{},*propertyGetter{},*propertyValid{},*binder{};
    int listKeyOffset{-1};
    unsigned bindingBytes{};
    std::array<int,3> linkedActors{};
    template<class Actors,class Cast> void SyncJobs(IL& il,const Actors& actors,const Cast& cast,bool seek){
        if(!physics.opened)return;
        auto& p=physics.policy;
        // Keep claiming native slots so Localify bypasses its global solver.
        // Binding repair and wind submission must stay active in either mode.
        p.mode=settings.mode;p.hz=settings.hz;
        p.interpolate=p.mode!=2 && settings.interpolate;
        p.warm=p.mode==1 && settings.warm;
        if(seek)++p.seek;
        auto& r=layout.reflect;
        for(size_t i=0;i<linkedActors.size();++i){
            auto& out=p.slots[i];
            auto a=std::find_if(actors.begin(),actors.end(),[&](const auto& v){return v.id && v.id==cast[i]&&v.animation;});
            auto* rig=a==actors.end()?nullptr:r.Object(il.gcTarget(a->animation),"_actorAnimationRig");
            auto* job=r.Object(rig,"_job");
            const void* key=nullptr;
            if(job && jobClass && r.objectClass(job)==jobClass && listKeyOffset>=0){
                auto* raw=static_cast<unsigned char*>(il.objectUnbox(job));
                if(raw)std::memcpy(&key,raw+listKeyOffset,sizeof(key));
            }
            if(key && out.list==key && linkedActors[i]==cast[i])continue;
            out={};linkedActors[i]=cast[i];
            if(!key)continue;
            out.list=key;
            if(!a->actorsAdded || !bindingBytes || !propertyGetter || !propertyValid)continue;
            auto* handles=il.Invoke(propertyGetter,il.objectUnbox(job));
            auto valid=[&](void* h){return h && r.objectClass(h)==manageClass && il.ReadBool(propertyValid,il.objectUnbox(h));};
            if(!valid(handles) && binder){
                auto* animator=r.Object(rig,"_animator");
                auto* data=r.Object(rig,"manageData");
                if(animator&&data&&r.objectClass(data)==layout.managerClass&&layout.Alive(il,data)){
                    void* args[]{animator,data};
                    handles=il.Invoke(binder,nullptr,args);
                }
            }
            if(valid(handles)){
                out.bytes=bindingBytes;
                std::memcpy(out.binding,il.objectUnbox(handles),out.bytes);
            }
        }
        physics.Publish();
    }
    struct ShotActor { void* pin{}; ShotPhysicsLease lease; };
    ShotPhysicsSample shotPhysics;
    std::array<ShotActor,3> shotActors{};
    std::array<int,2> shotOffsets{};
    void* shotSetter{};
    bool shotResolved{};
    unsigned shotFrames{},shotWrites{},shotRejects{};
    void ResolveShotPhysics(IL& il) {
        shotResolved=true;
        auto& r=layout.reflect;
        auto* dll=GetModuleHandleW(L"GameAssembly.dll");
        if(!dll || !layout.property || !il.methodGetParam) return;
        auto fromType=reinterpret_cast<void*(*)(void*)>(GetProcAddress(dll,"il2cpp_class_from_type"));
        auto offset=reinterpret_cast<int(*)(void*)>(GetProcAddress(dll,"il2cpp_field_get_offset"));
        auto flags=reinterpret_cast<unsigned(*)(void*)>(GetProcAddress(dll,"il2cpp_field_get_flags"));
        auto* prop=il.FindClass("ActorAnimation","ActorAnimationManagePropertyData");
        auto* setter=il.classGetMethod(layout.managerClass,"SetCommonPropertyData",1);
        auto* parameter=setter ? il.methodGetParam(setter,0) : nullptr;
        if(!offset || !flags || !fromType || !prop || !parameter || fromType(parameter)!=prop ||
           r.typeCode(parameter)!=0x11) return;
        const char* names[]{"weight","swingPowerWeight"};
        for(unsigned i=0;i<shotOffsets.size();++i){
            auto* field=r.getField(prop,names[i]);
            if(!field || (flags(field)&0x30) || r.typeCode(r.fieldType(field))!=0x0c) return;
            const int at=offset(field)-int(2*sizeof(void*));
            if(at<0 || at+int(sizeof(float))>layout.bytes || at>=layout.start) return;
            shotOffsets[i]=at;
        }
        shotSetter=setter;
    }
    void UpdateShotActor(IL& il,ShotActor& a,const ShotPhysicsSample& sample) {
        auto* mgr=a.pin?il.gcTarget(a.pin):nullptr;
        if(!mgr || !shotSetter || !layout.Alive(il,mgr)) return;
        alignas(16) SceneForces::Data value{};
        layout.reflect.readField(mgr,layout.property,value.data());
        std::array<float,2> effective{};
        for(unsigned i=0;i<effective.size();++i)
            std::memcpy(&effective[i],value.data()+shotOffsets[i],sizeof(float));
        auto next=a.lease;
        if(next.Plan(effective,sample)){
            for(unsigned i=0;i<effective.size();++i)
                std::memcpy(value.data()+shotOffsets[i],&effective[i],sizeof(float));
            void* args[]{value.data()};
            if(!il.InvokeSetter(shotSetter,mgr,args)){++shotRejects;return;}
            alignas(16) SceneForces::Data after{};
            layout.reflect.readField(mgr,layout.property,after.data());
            bool ok=true;
            for(unsigned i=0;i<effective.size();++i) {
                if(std::memcmp(&effective[i],after.data()+shotOffsets[i],sizeof(float))){
                    ok=false;next.owned&=~(1u<<i);
                }
            }
            if(ok)++shotWrites;else ++shotRejects;
        }
        a.lease=next;
    }
    void DropShotActor(IL& il,ShotActor& a) {
        if(a.pin){UpdateShotActor(il,a,{});il.gcFree(a.pin);}
        a={};
    }
    void ShotVolume(IL& il,const ShotPhysicsSample& sample) {
        shotPhysics=sample;++shotFrames;
        for(auto& a:shotActors) if(a.pin) UpdateShotActor(il,a,shotPhysics);
    }
    void ClearShotVolume(IL& il) {
        shotPhysics={};
        for(auto& a:shotActors) DropShotActor(il,a);
    }
    template<class Actors,class Bound>
    void BindShotActors(IL& il,const Actors& actors,const Bound& bound,bool discontinuity){
        if(!shotResolved && layout.property) ResolveShotPhysics(il);
        if(!shotSetter) return;
        if(discontinuity) ClearShotVolume(il);
        auto& r=layout.reflect;
        std::array<void*,3> desired{};
        for(unsigned i=0;i<desired.size();++i){
            if(!bound[i])continue;
            auto it=std::find_if(actors.begin(),actors.end(),[&](const auto& a){return a.id==bound[i] && a.animation;});
            if(it==actors.end())continue;
            auto* rig=r.Object(il.gcTarget(it->animation),"_actorAnimationRig");
            auto* mgr=r.Object(rig,"manageData");
            if(mgr && r.objectClass(mgr)==layout.managerClass && layout.Alive(il,mgr)) desired[i]=mgr;
        }
        for(auto& a:shotActors) if(a.pin){
            auto* mgr=il.gcTarget(a.pin);
            if(!mgr || std::find(desired.begin(),desired.end(),mgr)==desired.end())DropShotActor(il,a);
        }
        for(auto* mgr:desired) if(mgr){
            if(std::any_of(shotActors.begin(),shotActors.end(),[&](const auto& a){return a.pin && il.gcTarget(a.pin)==mgr;}))
                continue;
            auto it=std::find_if(shotActors.begin(),shotActors.end(),[](const auto& a){return !a.pin;});
            if(it!=shotActors.end()) it->pin=il.gcNew(mgr,false);
        }
        for(auto& a:shotActors) if(a.pin)UpdateShotActor(il,a,shotPhysics);
    }
    std::string ShotPhysicsStatus()const{
        return std::string(R"({"setter":)")+(shotSetter?"true":"false")+R"(,"frames":)"+std::to_string(shotFrames)+
            R"(,"writes":)"+std::to_string(shotWrites)+R"(,"rejected":)"+std::to_string(shotRejects)+
            R"(,"mask":)"+std::to_string(shotPhysics.mask)+R"(,"values":[)"+
            std::to_string(shotPhysics.values[0])+","+std::to_string(shotPhysics.values[1])+"]}";
    }
    void Release(IL& il) {
        ClearShotVolume(il);
        physics.Close();
        Clear(il);
        for(auto& s:sources) il.gcFree(s.pin);
        *this = {};
    }
    template<class Visitor> void Bind(IL& il, Visitor visit) {
        Release(il);
        auto* cls = il.FindClass("Campus.Common","GlobalWindVolume");
        auto* object = il.FindClass("UnityEngine","Object");
        auto* behaviour = il.FindClass("UnityEngine","Behaviour");
        auto* volume = il.FindClass("UnityEngine.Rendering","Volume");
        if(!cls || !object || !behaviour || !volume) return;
        layout.alive = il.FindMethodWithParams(object,"op_Implicit",1,"UnityEngine.Object");
        if(!layout.Resolve(il)) return;
        active = il.classGetMethod(behaviour,"get_isActiveAndEnabled",0);
        lateUpdate = il.classGetMethod(cls,"LateUpdate",0);

        auto& r = layout.reflect;
        typeField = r.getField(cls,"type");
        weight = r.getField(volume,"weight");
        priority = r.getField(volume,"priority");
        if(!active || !lateUpdate || !priority || r.typeCode(r.fieldType(priority))!=0x0c || !typeField || !weight ||
            r.typeCode(r.fieldType(weight))!=0x0c || r.typeCode(r.fieldType(typeField))!=0x11) return;
        const char* names[] = {"wavePower","waveFrequency","windWaveAmplitude","windWaveFrequency",
            "windWavePhase","windRangeMax","windRangeMin","windRangeFrequency","windRangePhase",
            "randomPower","randomFrequency","constantPower","vibrationPower","distanceGap"};
        for(size_t i=0;i<channels.size();++i) {
            auto* f = r.getField(cls,names[i]);
            if(!f || r.typeCode(r.fieldType(f))!=0x0c) return;
            channels[i] = f;
        }
        visit(cls,[&](void* source,void* go){
            int layer=il.ReadValue<int>(il.mGoGetLayer,go,-1);
            if(layer>=0 && layer<32)
                if(auto* pin=il.gcNew(source,false)) {
                    layers |= 1u<<layer;
                    sources.push_back({pin,layer});
                }
        });
    }

    struct Manager {void* pin{}; bool changed{}; Sample original{}, last{};};
    std::array<Manager,3> handles{};
    std::array<int,3> managerForSlot{-1,-1,-1};
    unsigned linked{};
    Sample frame{};
    const char* mode="idle";
    // GetJobData belongs to the single Campus root selected by SourcePause.
    // Resolve both inline value-type offsets from this build's metadata.
    void* jobData{};
    void* validRoot{};
    int clockOffset{-1};
    bool clockRequested{};
    bool timedDirector{};
    void BindClock(IL& il){
        timedDirector=false;
        // A Campus job can run even on stages with no wind volume.
        clockRequested=!sources.empty();
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        if(!module) return;
        auto size=reinterpret_cast<int(*)(void*,uint32_t*)>(GetProcAddress(module,"il2cpp_class_value_size"));
        auto offset=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_offset"));
        auto flags=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_flags"));
        auto fromType=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_class_from_type"));
        auto returns=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_method_get_return_type"));
        auto* job=il.FindClass("ActorAnimation","CampusActorAnimationJob");
        auto* swing=il.FindClass("ActorAnimation","ActorAnimationSwingJobSkeleton");
        auto* handle=il.FindClass("UnityEngine.Playables","PlayableHandle");
        if(!size || !offset || !flags || !fromType || !returns || !job || !swing || !handle) return;
        auto& r=layout.reflect;
        if(!r.getField || !r.fieldType || !r.typeCode) return;
        auto* skeleton=r.getField(job,"_swingJobSkeleton");
        auto* time=r.getField(swing,"_time");
        auto* st=skeleton?r.fieldType(skeleton):nullptr;
        auto* tt=time?r.fieldType(time):nullptr;
        if(!st || !tt || (flags(skeleton)&0x10) || (flags(time)&0x10) ||
           r.typeCode(st)!=0x11 || fromType(st)!=swing || r.typeCode(tt)!=0x0c) return;
        uint32_t align{};
        const int n=size(job,&align), m=size(swing,&align), header=int(2*sizeof(void*));
        const int a=offset(skeleton)-header, b=offset(time)-header;
        if(m<4 || n<m || n>65536 || a<0 || a>n-m || b<0 || b>m-4 || (a+b)%4) return;
        jobData=il.classGetMethod(handle,"GetJobData",0);
        validRoot=il.classGetMethod(handle,"IsValid",0);
        auto* result=jobData?returns(jobData):nullptr;
        if(!result || !validRoot || fromType(result)!=il.FindClass("System","IntPtr")) return;
        clockOffset=a+b;
        actorWind.Bind(il,r,a,m);
        // Identifying an actor needs only the NativeList header. The per-bone
        // filter also checks every row layout and may be unavailable separately.
        auto* listField=r.getField(swing,"dynamicBones");
        if(!listField || (flags(listField)&0x10))return;
        auto* listType=r.fieldType(listField);
        auto* listClass=listType?fromType(listType):nullptr;
        if(!listClass || r.typeCode(listType)!=0x15 || size(listClass,&align)!=sizeof(void*))return;
        auto* listData=r.getField(listClass,"m_ListData");
        const int nested=offset(listField)-header;
        if(!listData || offset(listData)!=header || nested<0 || nested>m-int(sizeof(void*)))return;
        listKeyOffset=a+nested;
        jobClass=job;
        Swing::Prepare(il);
        physics.Open();
        manageClass=il.FindClass("ActorAnimation","ActorAnimationManageProperty");
        if(!manageClass)return;
        propertyGetter=il.classGetMethod(job,"get_manageProperty",0);
        propertyValid=il.classGetMethod(manageClass,"IsValid",0);
        binder=il.FindMethodWithParams(manageClass,"Bind",2,"UnityEngine.Animator","ActorAnimationManageData");
        int bytes=size(manageClass,&align);
        if(propertyGetter && returns(propertyGetter) && fromType(returns(propertyGetter))==manageClass &&
           bytes>0 && bytes<=int(sizeof(StageSwingSlot::binding)))bindingBytes=bytes;
    }
    float Clock(IL& il,void* root)const{
        if(clockOffset<0 || !root || !il.ReadBool(validRoot,root)) return NAN;
        auto* bytes=il.ReadValue<const unsigned char*>(jobData,root);
        if(!bytes) return NAN;
        float value{};
        std::memcpy(&value,bytes+clockOffset,sizeof(value));
        return value;
    }
    // Only for a synchronously held Campus graph with a verified single job.
    // BindClock has checked the nested instance fields, float type and bounds.
    unsigned char* SeekClockField(IL& il,void* root,float observed) const {
        if(clockOffset<0 || !root || !il.ReadBool(validRoot,root)) return nullptr;
        auto* data=il.ReadValue<unsigned char*>(jobData,root);
        if(!data) return nullptr;
        auto* field=data+clockOffset;
        MEMORY_BASIC_INFORMATION page{};
        if(!VirtualQuery(field,&page,sizeof page) || page.State!=MEM_COMMIT ||
           (page.Protect&PAGE_GUARD) || !(page.Protect&PAGE_READWRITE) ||
           uintptr_t(field)-uintptr_t(page.BaseAddress)+sizeof(float)>page.RegionSize ||
           std::memcmp(field,&observed,sizeof observed)) return nullptr;
        return field;
    }
    struct StepStats {
        unsigned samples{}, writes{}, mismatches{}, changed{}, aligned{}, fallback{}, clockMismatch{};
        float jobTime{}, songTime{};
    };
    std::array<StepStats,3> stats{};
    StepStats directorStats{};
    std::array<float,3> verifiedEnd{};
    std::array<int,3> priorActors{};
    std::array<bool,3> directorWind{};
    // When a zero-delta director updates only part of a synchronized
    // group, advance the whole group manually to keep its clocks together.
    std::array<int,3> syncGroup{-1,-1,-1};
    void RejectGroup(size_t slot){
        if(slot>=syncGroup.size() || syncGroup[slot]<0) return;
        for(size_t i=0;i<syncGroup.size();++i)
            if(syncGroup[i]==syncGroup[slot]) directorWind[i]=false;
    }
    bool CanReuse(size_t slot) const {
        return slot<directorWind.size() && (!enabled || directorWind[slot]);
    }
    // Director.Evaluate runs Swing even with a zero stream delta. Scope the
    // wind around that call once per distinct manager, then restore ownership.
    // A shared manager cannot encode different job clocks at the same time.
    template<class Step>
    bool EvaluateDirector(IL& il,double seconds,Step step){
        if(std::any_of(actorWind.manual.begin(),actorWind.manual.end(),[](bool v){return v;}))
            timedDirector=false;
        directorWind.fill(false);
        syncGroup.fill(-1);
        // Even an unscaled or calm interval can precede a timed wind.
        // Keep currently equal slots together, without coupling distinct
        // clocks or separate managers. A partial fallback must not create
        // a permanent time difference on the next camera cut.
        if(enabled && clockRequested && frameValid){
            for(size_t i=0;i<verifiedEnd.size();++i){
                if(managerForSlot[i]<0 || !(verifiedEnd[i]>0) || !std::isfinite(verifiedEnd[i])) continue;
                for(size_t j=0;j<=i;++j){
                    if(managerForSlot[i]==managerForSlot[j] && verifiedEnd[i]==verifiedEnd[j]){
                        syncGroup[i]=int(j);
                        break;
                    }
                }
            }
        }
        if(enabled && frameValid && !activeCount) directorWind.fill(true);
        if(!enabled || !clockRequested || !activeCount || !frameValid){
            verifiedEnd={};
            return step();
        }
        auto visit=[&](auto& next,size_t i)->bool{
            for(;i<managerForSlot.size();++i){
                const auto id=managerForSlot[i];
                const auto first=managerForSlot.begin()+i;
                if(id<0 || std::find(managerForSlot.begin(),first,id)!=first) continue;
                // Do not override a shared manager for an unverified slot.
                bool ready=true;
                for(size_t j=0;j<managerForSlot.size();++j)
                    if(managerForSlot[j]==id && !(verifiedEnd[j]>0)) ready=false;
                if(actorWind.manual[id] || !ready) continue;
                return Evaluate(il,i,[&](){return next(next,i+1);},nullptr,seconds,0,0,true);
            }
            return step();
        };
        const bool ok=visit(visit,0);
        verifiedEnd={};
        return ok;
    }
    // No persistent writes to a shared manager. In particular, zero is a
    // command to stop a channel, not a request to inherit a previous force.
    template<class Step>
    bool Evaluate(IL& il,size_t slot,Step step,void* root,double seconds,int remaining,float delta,bool director=false){
        if(!enabled || slot>=managerForSlot.size() || managerForSlot[slot]<0) return step();
        auto& p=handles[managerForSlot[slot]];
        auto* mgr=p.pin?il.gcTarget(p.pin):nullptr;
        if(!mgr || !layout.Alive(il,mgr)) return step();
        auto& count=director?directorStats:stats[slot];
        const auto previous=count;
        ++count.samples;
        SceneForces::Data data{};
        auto read=[&](){
            layout.reflect.readField(mgr,layout.property,data.data());
            Sample value{};
            std::memcpy(value.data(),data.data()+layout.start,sizeof(value));
            return value;
        };
        auto write=[&](const Sample& value){
            std::memcpy(data.data()+layout.start,value.data(),sizeof(value));
            layout.writeField(mgr,layout.property,data.data());
        };
        const auto original=read();
        if(!director) incoming=original;
        const bool silent=muted || !actorWind.Follow(slot,director,managerForSlot);
        auto target=silent?Sample{}:frame;
        const bool nativeTime=director && timedDirector;
        const bool sync=!nativeTime && clockRequested && !silent && activeCount && (wave || randomPower || frame[8]);
        float expected{};
        bool adjusted=false;
        if(sync && director){
            // One lagging slot must not permanently disable an exact pair.
            // Never round or write back clocks. Only an exact majority may
            // share the aligned field. Any outlier still gets its own step.
            const int manager=managerForSlot[slot];
            unsigned members=0,best=0;
            float time=0;
            bool valid=true;
            for(size_t i=0;i<managerForSlot.size();++i){
                if(managerForSlot[i]!=manager) continue;
                ++members;
                const float t=verifiedEnd[i];
                if(stats[i].clockMismatch || !(t>0) || !std::isfinite(t)){valid=false;break;}
                unsigned matches=0;
                for(size_t j=0;j<managerForSlot.size();++j)
                    matches+=managerForSlot[j]==manager && verifiedEnd[j]==t;
                if(matches>best){best=matches;time=t;}
            }
            if(valid && best*2>members && StageWindClock::Align(target,time,seconds)){
                ++count.aligned;
                count.jobTime=time;
                count.songTime=float(seconds);
            }
            else ++count.fallback;
        }else if(sync){
            verifiedEnd[slot]=0;
            const float before=Clock(il,root);
            expected=before+delta;
            const double song=StageWindClock::StepTime(seconds,remaining,delta);
            if(std::isfinite(before) && before>=0 && !count.clockMismatch &&
               StageWindClock::Align(target,expected,song)){
                adjusted=true;
                count.songTime=float(song);
            }else ++count.fallback;
        }
        const bool overrideSample=std::memcmp(original.data(),target.data(),sizeof(target))!=0;
        if(overrideSample){
            ++count.writes;
            write(target);
            auto check=read();
            if(std::memcmp(check.data(),target.data(),sizeof(target))) ++count.mismatches;
        }
        const bool ok=step();
        if(ok && adjusted){
            const float observed=Clock(il,root);
            if(!std::isfinite(observed) || std::abs(observed-expected)>0.0005f)
                ++count.clockMismatch;
            else {verifiedEnd[slot]=count.jobTime=observed;++count.aligned;}
        }
        if(!layout.Alive(il,mgr)) return ok;
        auto after=read();
        if(std::memcmp(after.data(),target.data(),sizeof(target))) ++count.changed;
        if(director && ok && count.changed==previous.changed && count.mismatches==previous.mismatches &&
           count.fallback==previous.fallback){
            for(size_t i=0;i<managerForSlot.size();++i)
                if(managerForSlot[i]==managerForSlot[slot] && (!sync || verifiedEnd[i]==count.jobTime)){
                    directorWind[i]=true;
                }
        }
        if(overrideSample){
            bool restore=false;
            auto release=[&](int first,int end){
                const size_t bytes=(end-first)*sizeof(float);
                if(std::memcmp(target.data()+first,original.data()+first,bytes) &&
                   !std::memcmp(after.data()+first,target.data()+first,bytes)){
                    std::copy(original.begin()+first,original.begin()+end,after.begin()+first);
                    restore=true;
                }
            };
            release(0,3);release(3,15);release(15,17);
            if(restore) write(after);
        }
        return ok;
    }
    // Only submit wind input. Campus owns the graph, simulation clock and bones.
    void* nativeSetter{};
    unsigned nativeApplied{}, nativeRejected{}, nativeShared{};
    uint64_t activeSources{};
    // RefreshActors enumerates one owner scene. Only borrow a manager
    // independently confirmed by multiple original cast members in that scene.
    void (*setReference)(void*,void*,void*){};
    struct RigLink { void *rig{}, *manager{}, *field{}; bool refreshed{}; };
    unsigned refreshedMask{};
    // The rig creates stream property handles during initialization. Changing
    // manageData later must refresh those handles on the existing animator.
    bool RefreshProperties(IL& il,void* rig) {
        auto& r=layout.reflect;
        auto* animator=r.Object(rig,"_animator");
        if(!il.classGetMethod || !layout.Alive(il,animator) || !r.Object(rig,"_job")) return false;
        auto* update=il.classGetMethod(r.objectClass(rig),"UpdateManageProperty",1);
        void* args[]{animator};
        return update && il.InvokeSetter(update,rig,args);
    }
    std::array<RigLink,3> borrowed{};
    unsigned borrowedMask{}, missingRigMask{}, missingManagerMask{};
    void Unlink(IL& il,RigLink& link) {
        if(!link.rig) return;
        auto* rig=il.gcTarget(link.rig);
        auto* mgr=il.gcTarget(link.manager);
        if(rig && mgr && layout.reflect.Object(rig,"manageData")==mgr){
            setReference(rig,link.field,nullptr);
            if(link.refreshed && !layout.reflect.Object(rig,"manageData")) RefreshProperties(il,rig);
        }
        il.gcFree(link.manager);
        il.gcFree(link.rig);
        link={};
    }
    template<class Actors,class Bound>
    void ConnectImported(IL& il,const Actors& actors,const Bound& bound) {
        auto& r=layout.reflect;
        refreshedMask=borrowedMask=missingRigMask=missingManagerMask=0;
        void* shared=nullptr;
        unsigned peers=0;
        auto valid=[&](void* m){return m && r.objectClass(m)==layout.managerClass && layout.Alive(il,m);};
        auto rigOf=[&](const auto& a){return a.animation?r.Object(il.gcTarget(a.animation),"_actorAnimationRig"):nullptr;};
        for(size_t i=0;i<borrowed.size();++i){
            auto& link=borrowed[i];
            if(link.rig && std::none_of(actors.begin(),actors.end(),[&](const auto& a){
                return a.actorsAdded && bound[i] && a.id==bound[i] && rigOf(a)==il.gcTarget(link.rig);
            })) Unlink(il,link);
        }
        if(std::none_of(actors.begin(),actors.end(),[&](const auto& a){
            return a.actorsAdded && a.id && std::find(bound.begin(),bound.end(),a.id)!=bound.end();
        })) return;
        for(const auto& a:actors) {
            if(a.actorsAdded || !a.id) continue;
            auto* m=r.Object(rigOf(a),"manageData");
            if(!valid(m)) continue;
            if(shared && shared!=m){shared=nullptr;break;}
            shared=m;
            ++peers;
        }
        if(peers<2 || !setReference || !nativeSetter) shared=nullptr;
        for(size_t i=0;i<borrowed.size();++i){
            auto& link=borrowed[i];
            auto it=std::find_if(actors.begin(),actors.end(),[&](const auto& a){
                return bound[i] && a.id==bound[i] && a.actorsAdded;
            });
            auto* rig=it==actors.end()?nullptr:rigOf(*it);
            if(link.rig && (!shared || !rig || il.gcTarget(link.rig)!=rig ||
                il.gcTarget(link.manager)!=shared || r.Object(rig,"manageData")!=shared))
                Unlink(il,link);
            if(it==actors.end()) continue;
            if(!rig){missingRigMask|=1u<<i;continue;}
            auto* manager=r.Object(rig,"manageData");
            if(!manager && shared){
                int kind{};
                auto* field=r.Field(rig,"manageData",kind);
                if(field && kind==0x12){
                    auto* pin=il.gcNew(rig,false);
                    auto* owner=pin?il.gcNew(shared,false):nullptr;
                    if(owner){
                        link={pin,owner,field};
                        setReference(rig,field,shared);
                        manager=r.Object(rig,"manageData");
                        if(manager!=shared) Unlink(il,link);
                        else link.refreshed=RefreshProperties(il,rig);
                    }else if(pin) il.gcFree(pin);
                }
            }
            if(link.rig) borrowedMask|=1u<<i;
            if(link.refreshed) refreshedMask|=1u<<i;
            if(!valid(manager)) missingManagerMask|=1u<<i;
        }
    }
    void BindNativeSetter(IL& il) {
        if (sources.empty() || !il.methodGetParam) return;
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        if (!module) return;
        auto fromType=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_class_from_type"));
        setReference=reinterpret_cast<decltype(setReference)>(GetProcAddress(module,"il2cpp_field_set_value_object"));
        auto* setter=il.classGetMethod(layout.managerClass,"SetWindPropertyData",1);
        auto* data=il.FindClass("ActorAnimation","ActorAnimationManagePropertyData");
        auto* param=setter ? il.methodGetParam(setter,0) : nullptr;
        if (data && param && fromType && fromType(param)==data) nativeSetter=setter;
    }
    Sample ReadNative(void* mgr,SceneForces::Data& value) const {
        layout.reflect.readField(mgr,layout.property,value.data());
        Sample sample{};
        std::memcpy(sample.data(),value.data()+layout.start,sizeof(sample));
        return sample;
    }
    bool SendNative(IL& il,void* mgr,SceneForces::Data& value,const Sample& sample) const {
        std::memcpy(value.data()+layout.start,sample.data(),sizeof(sample));
        void* args[]{value.data()};
        return il.InvokeSetter(nativeSetter,mgr,args) && ReadNative(mgr,value)==sample;
    }
    void SubmitNative(IL& il) {
        nativeApplied=nativeShared=0;
        if (!frameValid || !nativeSetter) return;
        for (size_t index=0;index<handles.size();++index) {
            auto& lease=handles[index];
            auto* mgr=lease.pin ? il.gcTarget(lease.pin) : nullptr;
            if (!mgr || !layout.Alive(il,mgr)) continue;
            unsigned following=0, members=0;
            for (size_t i=0;i<managerForSlot.size();++i) {
                if (managerForSlot[i]!=int(index)) continue;
                ++members;
                following+=actorWind.follow[i];
            }
            if (!members) continue;
            // One shared manager cannot take contradictory inputs. Keep the
            // song for its followers and report the conflict to the console.
            if (following && following!=members) ++nativeShared;
            alignas(16) SceneForces::Data value{};
            const auto current=ReadNative(mgr,value);
            if (!std::all_of(current.begin(),current.end(),[](float v){return std::isfinite(v);})) {
                ++nativeRejected;
                continue;
            }
            incoming=current;
            if (lease.changed && current!=lease.last) lease.changed=false;
            const auto target=following ? frame : Sample{};
            const bool change=current!=target;
            const bool ok=!change || SendNative(il,mgr,value,target);
            if (!ok) ++nativeRejected;
            else if (change) {
                if (!lease.changed) lease.original=current;
                lease.last=target;
                lease.changed=true;
            }
            for (size_t i=0;i<managerForSlot.size();++i) {
                if (managerForSlot[i]!=int(index)) continue;
                auto& s=stats[i];
                ++s.samples;
                if (change) ++s.writes;
                if (!ok) ++s.mismatches;
                else if (!following || actorWind.follow[i]) nativeApplied |= 1u<<i;
            }
        }
    }
    void Drop(IL& il,Manager& p){
        if (p.pin && p.changed && nativeSetter) {
            auto* mgr=il.gcTarget(p.pin);
            alignas(16) SceneForces::Data value{};
            if (mgr && layout.Alive(il,mgr) && ReadNative(mgr,value)==p.last &&
                !SendNative(il,mgr,value,p.original)) ++nativeRejected;
        }
        if(p.pin) il.gcFree(p.pin);
        p={};
    }
    bool frameValid{};
    void Clear(IL& il){
        if(physics.opened){
            for(auto& slot:physics.policy.slots)slot={};
            linkedActors={};
            physics.Publish();
        }
        for(auto& link:borrowed) Unlink(il,link);
        refreshedMask=borrowedMask=missingRigMask=missingManagerMask=0;
        frameValid=false;
        activeSources=0;
        directorWind={};
        verifiedEnd={};
        for(auto& p:handles) Drop(il,p);
        managerForSlot.fill(-1);
        activeCount=linked=managers=nativeApplied=nativeShared=0;
        frame={};
        mode="idle";
        wave=steady=randomPower=0;
    }
    bool SampleFrame(IL& il,double seconds){
        frame={};
        wave=steady=randomPower=0;
        activeCount=0;
        activeSources=0;
        mode="idle";
        if(!enabled || sources.empty()) return false;
        mode="invalid";
        auto& r=layout.reflect;
        struct Layer {void* source;float priority,weight;};
        std::array<Layer,64> stack{};
        bool validSource=false;
        for(auto& s:sources){
            auto* o=il.gcTarget(s.pin);
            if(!layout.Alive(il,o)) continue;
            validSource=true;
            if(!il.ReadBool(active,o)) continue;
            if(!s.windows.empty() && std::isfinite(seconds) && !StageWindClock::Active(s.windows,seconds)){
                ++outsideWindows;
                continue;
            }
            float w{},p{};
            r.readField(o,weight,&w);
            r.readField(o,priority,&p);
            if(!std::isfinite(w) || !std::isfinite(p)) return false;
            if(w<=0) continue;
            const size_t sourceIndex=size_t(&s-sources.data());
            if(sourceIndex<64) activeSources|=uint64_t{1}<<sourceIndex;
            if(activeCount==stack.size()) return false;
            // Stable order for equal priorities, as in the Unity volume stack.
            size_t i=activeCount++;
            while(i && stack[i-1].priority>p){stack[i]=stack[i-1];--i;}
            stack[i]={o,p,std::min(w,1.f)};
        }
        if(!validSource) return false;
        if(!activeCount){mode="calm";lastSample={};return true;}
        std::array<float,14> v{};
        std::array<float,3> dir{};
        for(unsigned j=0;j<activeCount;++j){
            auto [source,rank,w]=stack[j];
            int type=-1;
            r.readField(source,typeField,&type);
            if(type!=0) return false;
            // The game's LateUpdate translates the authored transform into
            // GlobalWindParameter. Run it after the director even on a seek.
            if(!il.InvokeSetter(lateUpdate,source,nullptr)) return false;
            auto* param=r.Object(source,"_windParameter");
            if(!param) return false;
            const char* axes[]={"directionX","directionY","directionZ"};
            for(size_t k=0;k<3;++k){
                auto* value=r.Object(param,axes[k]);
                int kind{};
                auto* field=r.Field(value,"m_Value",kind);
                if(!field || kind!=0x0c) return false;
                float f{};
                r.readField(value,field,&f);
                if(!std::isfinite(f)) return false;
                dir[k]+=(f-dir[k])*w;
            }
            for(size_t i=0;i<v.size();++i){
                float f{};
                r.readField(source,channels[i],&f);
                if(!std::isfinite(f)) return false;
                v[i]+=(f-v[i])*w;
            }
        }
        if(v[12] || v[13]) return false;
        ++nativeSamples;
        if(activeCount>1) ++blendedSamples;
        wave=v[0]; randomPower=v[9]; steady=v[11];
        for(size_t k=0;k<3;++k) frame[k]=dir[k]*steady;
        std::copy(dir.begin(),dir.end(),frame.begin()+3);
        std::copy_n(v.begin(),11,frame.begin()+6);
        const float gain=settings.Gain();
        if(gain==0)frame={};
        else if(gain!=1)for(int i:{0,1,2,6,15})frame[i]*=gain;
        lastSample=frame;
        mode=activeCount>1?"blend":wave||randomPower||steady?"timeline":"calm";
        return true;
    }
    template<class Actors,class Bound>
    void Apply(IL& il,const Actors& actors,const Bound& bound,double seconds=NAN){
        const auto prior=managerForSlot;
        managerForSlot.fill(-1);
        linked=managers=0;
        frameValid=SampleFrame(il,seconds);
        if(!frameValid){
            nativeApplied=nativeShared=0;
            if(enabled) ++missingSamples;
            for(auto& p:handles) Drop(il,p);
            return;
        }
        auto& r=layout.reflect;
        std::array<void*,3> targets{};
        for(auto& a:actors) {
            if(!a.animation || !a.id || std::find(bound.begin(),bound.end(),a.id)==bound.end()) continue;
            auto* rig=r.Object(il.gcTarget(a.animation),"_actorAnimationRig");
            auto* mgr=r.Object(rig,"manageData");
            if(!mgr || r.objectClass(mgr)!=layout.managerClass || !layout.Alive(il,mgr)) continue;
            size_t i=std::find(bound.begin(),bound.end(),a.id)-bound.begin();
            if(i<targets.size()) targets[i]=mgr;
        }
        for(size_t i=0;i<targets.size();++i){
            if(prior[i]<0 || !targets[i] || priorActors[i]!=bound[i] ||
               il.gcTarget(handles[prior[i]].pin)!=targets[i]) verifiedEnd[i]=0;
            priorActors[i]=bound[i];
        }
        // Pin a shared manager only once, even after the cast is reordered.
        for(auto& p:handles) if(p.pin){
            auto* current=il.gcTarget(p.pin);
            if(!current || std::find(targets.begin(),targets.end(),current)==targets.end()) Drop(il,p);
        }
        for(size_t slot=0;slot<targets.size();++slot){
            auto* mgr=targets[slot];
            if(!mgr) continue;
            size_t i=0;
            while(i<handles.size() && (!handles[i].pin || il.gcTarget(handles[i].pin)!=mgr)) ++i;
            if(i==handles.size()){
                i=0;
                while(i<handles.size() && handles[i].pin) ++i;
                if(i==handles.size() || !(handles[i].pin=il.gcNew(mgr,false))) continue;
            }
            managerForSlot[slot]=static_cast<int>(i);
            ++linked;
        }
        for(const auto& h:handles) if(h.pin) ++managers;
    }
    std::string Status(unsigned nativeSources = 0) const {
        auto values=[](const Sample& sample){
            std::string result="[";
            for(float v:sample){
                if(result.size()>1) result+=",";
                result+=std::isfinite(v)?std::to_string(v):"null";
            }
            return result+"]";
        };
        std::string steps="[";
        for(const auto& item:stats){
            if(steps.size()>1) steps+=",";
            steps+=R"({"steps":)"+std::to_string(item.samples)+R"(,"writes":)"+std::to_string(item.writes)+
                R"(,"writeMismatch":)"+std::to_string(item.mismatches)+R"(,"changedDuringStep":)"+std::to_string(item.changed)+
                R"(,"clockAligned":)"+std::to_string(item.aligned)+R"(,"clockFallback":)"+std::to_string(item.fallback)+
                R"(,"clockMismatch":)"+std::to_string(item.clockMismatch)+R"(,"jobTime":)"+std::to_string(item.jobTime)+
                R"(,"windTime":)"+std::to_string(item.songTime)+"}";
        }
        return "{\"perSlot\":"+steps+"],\"director\":{\"samples\":"+std::to_string(directorStats.samples)+
            R"(,"clockAligned":)"+std::to_string(directorStats.aligned)+
            R"(,"clockFallback":)"+std::to_string(directorStats.fallback)+
            R"(,"windTime":)"+std::to_string(directorStats.songTime)+
            R"(,"writeMismatch":)"+std::to_string(directorStats.mismatches)+
            R"(,"changedDuringStep":)"+std::to_string(directorStats.changed)+
            "},\"sources\":"+std::to_string(nativeSources ? nativeSources : sources.size())+",\"active\":"+std::to_string(activeCount)+
            ",\"wave\":"+std::to_string(wave)+R"(,"constant":)"+std::to_string(steady)+R"(,"random":)"+std::to_string(randomPower)+",\"managers\":"+std::to_string(managers)+
            R"(,"nativeSetter":)"+(nativeSetter?"true":"false")+
            R"(,"controlWindows":)"+std::to_string(windowBindings)+
            R"(,"outsideWindows":)"+std::to_string(outsideWindows)+
            R"(,"activeSourceMask":)"+std::to_string(activeSources)+
            R"(,"appliedSlots":)"+std::to_string(nativeApplied)+
            R"(,"sharedConflicts":)"+std::to_string(nativeShared)+
            R"(,"rejected":)"+std::to_string(nativeRejected)+
            R"(,"propertyRefreshMask":)"+std::to_string(refreshedMask)+
            R"(,"borrowedMask":)"+std::to_string(borrowedMask)+
            R"(,"missingRigMask":)"+std::to_string(missingRigMask)+
            R"(,"missingManagerMask":)"+std::to_string(missingManagerMask)+
            R"(,"linked":)"+std::to_string(linked)+R"(,"slotManagers":[)"+
            std::to_string(managerForSlot[0])+","+std::to_string(managerForSlot[1])+","+std::to_string(managerForSlot[2])+"]"+
            ",\"mode\":\""+mode+"\",\"frequency\":"+std::to_string(frame[7])+
            ",\"amplitude\":"+std::to_string(frame[8])+
            R"(,"nativeSamples":)"+std::to_string(nativeSamples)+R"(,"blendedSamples":)"+std::to_string(blendedSamples)+
            R"(,"missingSamples":)"+std::to_string(missingSamples)+R"(,"muted":)"+(muted?"true":"false")+
            R"(,"incoming":)"+values(incoming)+R"(,"lastSample":)"+values(lastSample)+"}";
    }
};
}

