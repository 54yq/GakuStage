#pragma once
#include <array>
#include <bitset>
#include <cstdint>
#include <cstring>
#include <Windows.h>

namespace GakuStage::external {
// The manager is shared, but the input flags of each Campus job belong to
// that player alone. Never change a manager between jobs in one director pass.
struct StageActorWind {
    std::array<bool,3> follow{true,true,true};
    std::array<bool,3> manual{};
    using Slots=std::array<int,3>;
    bool Follow(size_t slot,bool director,const Slots& managers) const {
        if(!director) return follow[slot];
        for(size_t i=0;i<follow.size();++i)
            if(managers[i]==managers[slot] && follow[i]) return true;
        return false;
    }
    struct List {
        unsigned char* data{};
        int32_t count{},capacity{};
        uint32_t allocator{},padding{};
    };
    int listOffset{-1},stride{},flag{};
    template<class IL,class Reflection>
    void Bind(IL& il,Reflection& r,int skeletonOffset,int skeletonSize){
        listOffset=-1;
        auto* module=GetModuleHandleW(L"GameAssembly.dll");
        if(!module) return;
        auto size=reinterpret_cast<int(*)(void*,uint32_t*)>(GetProcAddress(module,"il2cpp_class_value_size"));
        auto offset=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_offset"));
        auto flags=reinterpret_cast<int(*)(void*)>(GetProcAddress(module,"il2cpp_field_get_flags"));
        auto fromType=reinterpret_cast<void*(*)(void*)>(GetProcAddress(module,"il2cpp_class_from_type"));
        auto name=reinterpret_cast<char*(*)(void*)>(GetProcAddress(module,"il2cpp_type_get_name"));
        auto release=reinterpret_cast<void(*)(void*)>(GetProcAddress(module,"il2cpp_free"));
        if(!size || !offset || !flags || !fromType || !name || !release) return;
        auto* swing=il.FindClass("ActorAnimation","ActorAnimationSwingJobSkeleton");
        auto* row=il.FindClass("ActorAnimation","ActorSwingJobDynamicBone");
        auto* header=il.FindClass("Unity.Collections.LowLevel.Unsafe","UntypedUnsafeList");
        uint32_t align{};
        if(!swing || !row || !header || size(header,&align)!=sizeof(List)) return;
        auto field=[&](void* klass,const char* key,int code=0)->int{
            auto* f=r.getField(klass,key);
            auto* type=f?r.fieldType(f):nullptr;
            if(!type || (flags(f)&0x10) || (code && r.typeCode(type)!=code)) return -1;
            return offset(f)-int(2*sizeof(void*));
        };
        const int nested=field(swing,"dynamicBones",0x15);
        if(nested<0 || nested>skeletonSize-int(sizeof(void*)) ||
           field(header,"Ptr")!=0 || field(header,"m_length",0x08)!=8 || field(header,"m_capacity",0x08)!=12) return;
        auto* type=r.fieldType(r.getField(swing,"dynamicBones"));
        auto* list=fromType(type);
        if(!list || size(list,&align)!=sizeof(void*) || field(list,"m_ListData")!=0) return;
        char* label=name(type);
        if(!label) return;
        const bool matched=std::strstr(label,"NativeList") && std::strstr(label,"ActorAnimation.ActorSwingJobDynamicBone");
        release(label);
        stride=size(row,&align);
        flag=field(row,"useWindGlobalForce",0x02);
        if(!matched || stride<=0 || stride>65536 || flag<0 || flag>=stride || field(row,"wind",0x0c)<0) return;
        listOffset=skeletonOffset+nested;
    }
    static constexpr size_t maxRows=2048;
    struct Snapshot {
        List list{};
        void* root{};
        std::bitset<maxRows> changed;
    };
    static bool Writable(const List& l,int stride){
        if(l.count<0 || l.count>int(maxRows) || l.capacity<l.count) return false;
        if(!l.count) return true;
        MEMORY_BASIC_INFORMATION m{};
        if(!l.data || !VirtualQuery(l.data,&m,sizeof m) || m.State!=MEM_COMMIT ||
           (m.Protect&PAGE_GUARD) || !(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE))) return false;
        return uintptr_t(l.data)-uintptr_t(m.BaseAddress)+size_t(l.count)*stride<=m.RegionSize;
    }
    bool Read(const unsigned char* job,List& l) const {
        if(!job || listOffset<0) return false;
        __try {
            const List* p{};
            std::memcpy(&p,job+listOffset,sizeof p);
            if(!p) return false;
            std::memcpy(&l,p,sizeof l);
            return Writable(l,stride);
        } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    template<class IL,class Wind,class Playback,class Bound,class Step>
    bool Director(IL& il,Wind& wind,Playback& playback,const Bound& bound,double t,Step step){
        manual.fill(false);
        auto evaluate=[&]{return wind.EvaluateDirector(il,t,step);};
        if(!wind.enabled || !wind.frameValid || !wind.activeCount || wind.muted ||
           (follow[0] && follow[1] && follow[2])) return evaluate();
        const auto managers=wind.managerForSlot;
        std::array<bool,3> mixed{};
        for(size_t i=0;i<follow.size();++i)
            if(managers[i]>=0 && !follow[i] && Follow(i,true,managers)) mixed[managers[i]]=true;
        if(!mixed[0] && !mixed[1] && !mixed[2]) return evaluate();
        std::array<Snapshot,3> rows{};
        auto read=[&](void* root,List& list){
            return listOffset>=0 && root && il.ReadBool(wind.validRoot,root) &&
                Read(il.template ReadValue<const unsigned char*>(wind.jobData,root),list);
        };
        // Validate every participant before writing. An unavailable layout,
        // unverified graph or alias requires the ordinary per-slot manual path.
        for(size_t i=0;i<rows.size();++i){
            const int id=managers[i];
            if(id<0 || !mixed[id]) continue;
            auto& row=rows[i];
            row.root=playback.WindJobRoot(bound[i]);
            auto& l=row.list;
            if(!read(row.root,l)){manual[id]=true; continue;}
            for(size_t j=0;j<i;++j){
                auto& prior=rows[j].list;
                if(prior.count>0 && l.count>0 &&
                   uintptr_t(prior.data)<uintptr_t(l.data)+size_t(l.count)*stride &&
                   uintptr_t(l.data)<uintptr_t(prior.data)+size_t(prior.count)*stride)
                    manual[id]=manual[managers[j]]=true;
            }
            if(!follow[i]) for(int k=0;k<l.count;++k)
                if(l.data[k*stride+flag]>1) manual[id]=true;
        }
        auto restore=[&]{
            for(auto& row:rows) if(row.changed.any()){
                List current{};
                if(!read(row.root,current) || current.data!=row.list.data || current.count!=row.list.count) continue;
                for(int k=0;k<current.count;++k)
                    if(row.changed[k] && !current.data[k*stride+flag]) current.data[k*stride+flag]=1;
            }
        };
        struct Restore {decltype(restore)& fn; ~Restore(){fn();}} guard{restore};
        for(size_t i=0;i<rows.size();++i){
            const int id=managers[i];
            if(id<0 || !mixed[id] || manual[id] || follow[i]) continue;
            auto& row=rows[i];
            for(int k=0;k<row.list.count;++k){
                auto& value=row.list.data[k*stride+flag];
                if(value){row.changed.set(k);value=0;}
            }
        }
        return evaluate();
    }
};
}
