#pragma once
#include "ExternalSceneForces.hpp"
#include "StageWindClock.hpp"
#include "StageActorWind.hpp"

namespace GakuStage::external {
// Sample once per timeline pose. All players share the same wind at that pose.
struct LiveWind {
    using IL = UnityIl2CppBridge;
    using Sample = EnvironmentalChannels::Sample;
    SceneForces layout;
    struct Source { void* pin; int layer; };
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
    void Release(IL& il) {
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

    struct Manager {void* pin{};};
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
    void Drop(IL& il,Manager& p){
        if(p.pin) il.gcFree(p.pin);
        p={};
    }
    bool frameValid{};
    void Clear(IL& il){
        frameValid=false;
        directorWind={};
        verifiedEnd={};
        for(auto& p:handles) Drop(il,p);
        managerForSlot.fill(-1);
        activeCount=linked=managers=0;
        frame={};
        mode="idle";
        wave=steady=randomPower=0;
    }
    bool SampleFrame(IL& il){
        frame={};
        wave=steady=randomPower=0;
        activeCount=0;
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
            float w{},p{};
            r.readField(o,weight,&w);
            r.readField(o,priority,&p);
            if(!std::isfinite(w) || !std::isfinite(p)) return false;
            if(w<=0) continue;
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
        lastSample=frame;
        mode=activeCount>1?"blend":wave||randomPower||steady?"timeline":"calm";
        return true;
    }
    template<class Actors,class Bound>
    void Apply(IL& il,const Actors& actors,const Bound& bound){
        const auto prior=managerForSlot;
        managerForSlot.fill(-1);
        linked=managers=0;
        frameValid=SampleFrame(il);
        if(!frameValid){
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
    std::string Status() const {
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
            "},\"sources\":"+std::to_string(sources.size())+",\"active\":"+std::to_string(activeCount)+
            ",\"wave\":"+std::to_string(wave)+R"(,"constant":)"+std::to_string(steady)+R"(,"random":)"+std::to_string(randomPower)+",\"managers\":"+std::to_string(managers)+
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

