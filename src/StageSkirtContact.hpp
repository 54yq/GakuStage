#pragma once
#include "UnityStageRuntime.hpp"
#include "StageMath.hpp"

namespace GakuStage::external {
// Read-only rig diagnostics. Native Swing owns skirt contacts and rotations.
struct SkirtContact {
    using IL=UnityIl2CppBridge;
    unsigned chainCount{};
    float legLength{};
    void* position{};

    static float Dot(Vector3 a,Vector3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static float Length(Vector3 a){return std::sqrt(Dot(a,a));}
    // Tangent from the cloth pivot to a tapered leg capsule, in a radial plane.
    static float Required(Vector3 pivot,Vector3 out,Vector3 vertical,Vector3 thigh,Vector3 knee,float length,float reach){
        float angle=0.f;
        for(int j=2;j<=10;++j){
            float t=j*.1f;
            auto v=Vector3::Lerp(thigh,knee,t)-pivot;
            float x=Dot(v,out), y=Dot(v,vertical);
            float d=std::hypot(x,y);
            float radius=length*(.315f-.075f*t);
            if(d<.001f || y<.03f || d>reach+radius || x<=-radius) continue;
            float tangent=std::atan2(x,y)+std::asin(std::min(.94f,radius/d));
            angle=std::max(angle,tangent);
        }
        return std::min(angle,1.55f);
    }
    Vector3 Pos(IL& il,void* ref) const {return il.ReadValue<Vector3>(position,il.gcTarget(ref));}
    template<class Bones>
    void Bind(IL& il,void* obj,void* children,const Bones& bones){
        chainCount=0;
        legLength=0;
        auto* t=il.FindClass("UnityEngine","Transform");
        if(!t || !children) return;
        for(int i=0;i<5;i++) if(!bones[i].handle) return;
        position=il.classGetMethod(t,"get_position",0);
        auto* child=il.classGetMethod(t,"GetChild",1);
        auto* count=il.classGetMethod(t,"get_childCount",0);
        if(!position || !child || !count) return;
        auto at=[&](int i){return Pos(il,bones[i].handle);};
        Vector3 center=Vector3::Lerp(at(1),at(2),.5f);
        legLength=(Length(at(3)-at(1))+Length(at(4)-at(2)))*.5f;
        if(!(legLength>.15f && legLength<.8f)) return;
        bool inactive=false;
        void* args[]{il.typeGetObject(il.classGetType(t)),&inactive};
        auto* list=il.Invoke(children,obj,args);
        if(!list) return;
        auto** items=reinterpret_cast<void**>(static_cast<char*>(list)+32);
        for(uintptr_t i=0;i<il.arrayLength(list) && chainCount<32;i++){
            auto* joint=items[i];
            if(!joint) continue;
            auto name=LiveBundleMountRunner::ReadString(il.Invoke(il.mObjectGetName,joint));
            if(name.find(L"Skirt1_S")==name.npos && name.find(L"Skirt01_S")==name.npos) continue;
            void* tip=joint;
            int zero=0; void* index[]{&zero};
            for(int j=0;j<6 && il.ReadValue<int>(count,tip)==1;j++){
                auto* next=il.Invoke(child,tip,index);
                if(!next) break;
                tip=next;
            }
            if(joint==tip) continue;
            auto point=il.ReadValue<Vector3>(position,tip);
            auto radial=point-center;
            radial.y=0;
            if(Length(radial)<.025f) continue;
            ++chainCount;
        }
    }
};
} // namespace GakuStage::external
