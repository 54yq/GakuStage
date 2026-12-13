#pragma once
#include "UnityStageRuntime.hpp"

namespace GakuStage {
class StageWaterEffects {
    using IL=UnityIl2CppBridge;
    using Vec=std::array<float,3>;
    using Quat=std::array<float,4>;
    struct Cue {
        const wchar_t* name;
        double start,end;
        void* particle{};
        bool inside{};
    };
    // all-003 Effect/ControlPlayableAsset, clipIn=0, timeScale=1.
    std::array<Cue,5> cues{{
        {L"eff_ps_live_water_jet_003_in_cut-064",89.2,89.73333333333333},
        {L"eff_ps_live_water_jet_003_in_cut-066",92.71666666666667,96.16666666666667},
        {L"eff_ps_live_water_jet_003_in_cut-067",96.75,99.26666666666667},
        {L"eff_ps_live_water_jet_003_in_cut-072",104.66666666666667,105.5},
        {L"eff_ps_live_water_splash_jet_002_in_cut-066",92.76666666666667,96.16666666666667}
    }};
    void *emitter{}, *simulate{}, *active{}, *transform{}, *getPosition{}, *getRotation{}, *setPose{}, *particleCount{};
    std::vector<void*> lensChildren;
    void *overlay{};
    bool aligned{}, lensActive{}, lensPlaced{};
    float depth{};
    bool Pose(IL& il,void* target,void* source) {
        if(!target || !source) return false;
        auto p=il.ReadValue<Vec>(getPosition,source,{NAN,NAN,NAN});
        auto q=il.ReadValue<Quat>(getRotation,source,{NAN,NAN,NAN,NAN});
        if(!std::isfinite(p[0]+p[1]+p[2]+q[0]+q[1]+q[2]+q[3])) return false;
        void* args[]{p.data(),q.data()};
        return il.InvokeSetter(setPose,target,args);
    }
    int drops{-1};
    unsigned resamples{};
    double previous{-1};
public:
    template<class Visitor,class Name>
    void Bind(IL& il,Visitor visit,Name name) {
        auto* ps=il.FindClass("UnityEngine","ParticleSystem");
        auto* tr=il.FindClass("UnityEngine","Transform");
        auto* go=il.FindClass("UnityEngine","GameObject");
        if (!ps || !tr || !go) return;
        transform=il.classGetMethod(go,"get_transform",0);
        active=il.classGetMethod(go,"get_activeInHierarchy",0);
        getPosition=il.classGetMethod(tr,"get_position",0);
        getRotation=il.classGetMethod(tr,"get_rotation",0);
        setPose=il.classGetMethod(tr,"SetPositionAndRotation",2);
        simulate=il.classGetMethod(ps,"Simulate",4);
        particleCount=il.classGetMethod(ps,"get_particleCount",0);
        auto* parent=il.classGetMethod(tr,"get_parent",0);
        if(!transform || !active || !getPosition || !getRotation || !setPose || !simulate || !parent) return;
        visit(ps,[&](void* component,void* owner){
            const auto label=name(owner);
            for(auto& c:cues) if(label==c.name && !c.particle) {
                c.particle=il.gcNew(component,false);
                if(!emitter && &c!=&cues.back()){
                    auto* node=il.Invoke(parent,il.Invoke(transform,owner));
                    if(node && name(il.Invoke(il.mComponentGetGo,node))==L"eff_watergun_root")
                        if(auto* anchor=il.Invoke(parent,node); anchor &&
                           name(il.Invoke(il.mComponentGetGo,anchor))==L"Opt_Prop_Watergun")
                            emitter=il.gcNew(anchor,false);
                } else if(&c==&cues.back()){
                    auto* node=il.Invoke(parent,il.Invoke(transform,owner));
                    auto* count=il.classGetMethod(tr,"get_childCount",0);
                    if(node && count && name(il.Invoke(il.mComponentGetGo,node))==L"overlay" &&
                       il.ReadValue<int>(count,node,0)==1) overlay=il.gcNew(node,false);
                }
            }
            if(label.starts_with(L"ps_water_") && particleCount){
                auto* node=il.Invoke(parent,il.Invoke(transform,owner));
                if(node && name(il.Invoke(il.mComponentGetGo,node))==L"water_drop_cam_const")
                    if(auto* pin=il.gcNew(component,false)) lensChildren.push_back(pin);
            }
        });
    }
    void Align(IL& il,void* prop) {
        aligned=emitter && Pose(il,il.gcTarget(emitter),prop);
    }
    bool HasEmitter() const { return emitter!=nullptr; }
    void BeginRender() { lensPlaced=false; }
    void RecordPlacement(IL& il,void* target,float distance) {
        if(lensActive && overlay && il.gcTarget(overlay)==target){
            lensPlaced=true;
            depth=distance;
        }
    }
    void Sample(IL& il,double time,bool enabled,bool seek,bool camera) {
        if(!simulate) return;
        bool jump=seek || previous<0 || time<previous || time-previous>.15;
        lensActive=false;
        for(auto& c:cues) {
            const bool lens=&c==&cues.back();
            auto* ps=c.particle ? il.gcTarget(c.particle) : nullptr;
            const bool inside=enabled && (lens?camera:aligned) && time>=c.start && time<c.end &&
                ps && il.ReadBool(active,il.Invoke(il.mComponentGetGo,ps));
            // The director normally advances these systems. Rebuild only on
            // entry/discontinuities after both attachment poses are final.
            if(inside && (jump || !c.inside)){
                float elapsed=float(time-c.start);
                bool children=true,restart=true,fixed=true;
                void* args[]{&elapsed,&children,&restart,&fixed};
                if(il.InvokeSetter(simulate,ps,args)) ++resamples;
            }
            if(lens) lensActive=inside;
            c.inside=inside;
        }
        if(time!=previous || jump || !lensActive){
            drops=lensActive ? 0 : -1;
            if(lensActive) for(auto* h:lensChildren) if(auto* p=il.gcTarget(h))
                drops+=il.ReadValue<int>(particleCount,p,0);
        }
        previous=time;
    }
    std::string Status() const {
        return "{\"propAligned\":"+std::string(aligned?"true":"false")+
            ",\"lensActive\":"+(lensActive?"true":"false")+",\"lensParticles\":"+std::to_string(drops)+
            ",\"lensPlaced\":"+(lensActive && lensPlaced?"true":"false")+
            ",\"lensDepth\":"+std::to_string(lensActive && lensPlaced?depth:0.f)+
            ",\"resamples\":"+std::to_string(resamples)+"}";
    }
    void Reset(IL& il) {
        if(overlay) il.gcFree(overlay);
        if(emitter) il.gcFree(emitter);
        for(auto& c:cues) if(c.particle) il.gcFree(c.particle);
        for(auto* h:lensChildren) il.gcFree(h);
        *this={};
    }
};
}
