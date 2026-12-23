#pragma once
#include "../../include/GakuSwingPhysics.h"
#include "../../include/GakuSwingPolicy.h"
#include "StageSolver.hpp"

namespace GakuStage::Swing {
inline GakuHostApi host{};
inline GakuSwingPhysicsServiceV1 physics{};
inline GakuSwingPolicyServiceV1 control{};
inline GakuHookService hooks{};
inline std::vector<void*> acquired;
inline bool burstReady{};
inline void BindHost(const GakuHostApi& h){
    host=h;
    if(!h.queryService)return;
    auto query=[&](auto& api,const char* name){
        if(h.queryService(h.hostContext,name,1,sizeof(api),&api)!=GAKU_OK ||
           api.abiVersion!=1 || api.structSize<sizeof(api))api={};
    };
    query(physics,GAKU_SERVICE_SWING_PHYSICS);
    query(control,GAKU_SERVICE_SWING_POLICY);
    query(hooks,GAKU_SERVICE_HOOKS);
    if(!hooks.acquireBatch||!hooks.release)hooks={};
    if(!physics.acquireTarget||!physics.releaseTarget||!physics.registerSolver||
       !physics.unregisterSolver||!physics.getSnapshot)physics={};
    if(!control.getSnapshot||!control.submitPolicy||!control.acquireLease||
       !control.releaseLease||!control.getLeaseState||!control.getRuntimeStats)control={};
}

inline const auto& BurstEntries(){
    static const auto found=FindBurstTargets();
    return found.processAnimation;
}

// Stock 1.2.2 predates swing-physics. Use only Loader's exclusive batch
// service, never chain onto another owner's trampoline. Each target has
// a permanent original slot, including across unmount and reacquisition.
struct Classic {
    static constexpr size_t limit=16;
    inline static void* originals[limit+1]{};
    std::vector<void*> targets;
    template<size_t I> static void Burst(void* job,void* stream){
        struct Args {void *job,*stream;} a{job,stream};
        Enter(job,stream,[](void* arg){
            auto& a=*static_cast<Args*>(arg);
            reinterpret_cast<void(*)(void*,void*)>(originals[I])(a.job,a.stream);
        },&a);
    }
    static void Managed(void* job,void* stream,void* method){
        struct Args {void *job,*stream,*method;} a{job,stream,method};
        Enter(job,stream,[](void* arg){
            auto& a=*static_cast<Args*>(arg);
            reinterpret_cast<void(*)(void*,void*,void*)>(originals[limit])(a.job,a.stream,a.method);
        },&a);
    }
    template<size_t... I> static auto Entries(std::index_sequence<I...>){
        return std::array{&Burst<I>...};
    }
    bool Acquire(const std::vector<void*>& entries){
        if(!hooks.acquireBatch||entries.size()>limit||!available)return false;
        if(!targets.empty())return true;
        static auto callbacks=Entries(std::make_index_sequence<limit>{});
        GakuHookRequest requests[limit+1]{};
        unsigned n{};
        for(size_t i=0;i<entries.size();++i)
            requests[n++]={entries[i],reinterpret_cast<void*>(callbacks[i]),&originals[i]};
        if(managedTarget)requests[n++]={managedTarget,reinterpret_cast<void*>(&Managed),&originals[limit]};
        if(!n||hooks.acquireBatch(hooks.context,n,requests)!=GAKU_OK)return false;
        for(unsigned i=0;i<n;++i)targets.push_back(requests[i].target);
        return true;
    }
    void Release(){
        for(auto t:targets)hooks.release(hooks.context,t);
        targets.clear();
    }
};
inline Classic classic;

// Loader keeps shared trampolines until exit. Only the session callbacks are
// removed on unmount. Never install a second private detour.
inline bool Targets(){
    if(!available||!physics.acquireTarget)return false;
    auto acquire=[](void* target,unsigned kind){
        if(!target||std::find(acquired.begin(),acquired.end(),target)!=acquired.end())return;
        GakuSwingTargetDescV1 d{1,sizeof(d),target,kind,0};
        if(physics.acquireTarget(physics.context,&d)==GAKU_OK)acquired.push_back(target);
    };
    acquire(managedTarget,GAKU_SWING_TARGET_MANAGED);
    if(!burstReady && GetModuleHandleW(L"lib_burst_generated.dll")){
        const auto& entries=BurstEntries();
        if(entries.size()<=16){
            for(auto target:entries)acquire(target,GAKU_SWING_TARGET_BURST);
            burstReady=std::all_of(entries.begin(),entries.end(),
                [](void* t){return std::find(acquired.begin(),acquired.end(),t)!=acquired.end();});
        }
    }
    return !acquired.empty();
}

inline void Solve(void*,void*,void* skeleton,void* stream,uintptr_t,GakuSwingInvokeOriginalFn original,void* ctx){
    Enter(skeleton,stream,original,ctx);
}

// With a public provider, wrap its calculation with just the scoped repair.
// Managed wrappers may nest a Burst dispatch on the same worker.
struct Repairs {
    std::optional<StageControl::Scope> stack[8];
    unsigned depth{};
};
inline thread_local Repairs repairs;
inline void Before(void*,void*,void* skeleton,void*,uintptr_t,uint32_t){
    unsigned i=repairs.depth++;
    if(i<std::size(repairs.stack)&&skeleton&&available)
        repairs.stack[i].emplace(skeleton,CollectRegions(skeleton).items[0].list);
}
inline void After(void*,void*,void*,void*,uint32_t){
    if(repairs.depth && --repairs.depth<std::size(repairs.stack))repairs.stack[repairs.depth].reset();
}

struct Session {
    uint64_t solver{},injector{},lease{};
    StageSwingFn legacy{};
    StageSwingPolicy submitted{};
    bool sent{},mismatch{};
    uint64_t retryAfter{};
    const char* route="idle";
    bool localify{};
    void Close(){
        StageSwingPolicy empty{};
        Update(&empty,nullptr);
        classic.Release();
        if(legacy)legacy(&empty,nullptr);
        if(injector)physics.unregisterPoseInjector(physics.context,injector);
        if(solver)physics.unregisterSolver(physics.context,solver);
        if(lease)control.releaseLease(control.context,lease);
        StageControl::installed=false;
        *this={};
    }
    bool Fail(){
        bool present=localify;
        Close();
        localify=present;
        route="conflict";
        retryAfter=GetTickCount64()+1000;
        return false;
    }
    bool Public(const StageSwingPolicy& p,StageSwingStats& stats){
        uint32_t state{};
        if(lease && (control.getLeaseState(control.context,lease,&state)!=GAKU_OK||
                      state!=GAKU_SWING_LEASE_ACTIVE)){
            control.releaseLease(control.context,lease);
            lease=0;
            sent=false;
        }
        if(!lease && (control.acquireLease(control.context,"GakuStage",GAKU_SWING_POLICY_SCOPE_SLOTS,
            GAKU_SWING_POLICY_ACQUIRE_EXCLUSIVE,&lease,&state)!=GAKU_OK||!lease||
            state!=GAKU_SWING_LEASE_ACTIVE))return Fail();
        if(!injector){
            if(!physics.registerPoseInjector||!physics.unregisterPoseInjector||!available)return Fail();
            GakuSwingPoseInjectorV1 hook{1,sizeof(hook),"GakuStage.binding",nullptr,nullptr,
                GAKU_SWING_TARGET_MASK_BURST|GAKU_SWING_TARGET_MASK_MANAGED,0,Before,After};
            if(physics.registerPoseInjector(physics.context,&hook,&injector)!=GAKU_OK)return Fail();
        }
        if(!sent||std::memcmp(&p,&submitted,sizeof(p))){
            GakuSwingSlotTargetV1 slots[3]{};
            uint32_t count{};
            for(auto& slot:p.slots){
                if(!slot.list)continue;
                if(std::any_of(slots,slots+count,[&](auto& v){return v.listKey==slot.list;}))continue;
                slots[count++]={1,sizeof(slots[0]),slot.list,slot.bytes?slot.binding:nullptr,slot.bytes,
                    uint32_t(slot.bytes?GAKU_SWING_BINDING_ACTOR_MANAGE_PROPERTY:GAKU_SWING_BINDING_NONE)};
            }
            // Stage auto is a fixed 60 Hz schedule, not provider AutoSmooth.
            GakuSwingPolicyRequestV1 req{1,sizeof(req)};
            req.mode=p.mode==2?GAKU_SWING_POLICY_MODE_NATIVE:GAKU_SWING_POLICY_MODE_FIXED_HZ;
            req.targetHz=p.mode==1?p.hz:60;
            if(p.interpolate)req.policyFlags|=GAKU_SWING_POLICY_FLAG_INTERPOLATE;
            if(p.warm)req.policyFlags|=GAKU_SWING_POLICY_FLAG_WARM_ON_SEEK;
            req.warmSteps=p.mode==2?0:3;
            req.seekGeneration=p.seek;
            req.slots=slots;
            req.slotCount=count;
            if(control.submitPolicy(control.context,lease,&req)!=GAKU_OK)return Fail();
            submitted=p;
            sent=true;
        }
        StageControl::installed=true;
        Update(&p,&stats);
        GakuSwingRuntimeStatsV1 rt{1,sizeof(rt)};
        if(control.getRuntimeStats(control.context,sizeof(rt),&rt)!=GAKU_OK)return Fail();
        stats.available=rt.available;
        stats.steps=rt.steps;
        stats.holds=rt.holds;
        stats.warmSteps=rt.warmSteps;
        stats.smooth=rt.smooth;
        stats.duplicates=rt.duplicates;
        stats.repaired+=rt.repaired;
        const unsigned expected=p.mode==2?GAKU_SWING_POLICY_MODE_NATIVE:GAKU_SWING_POLICY_MODE_FIXED_HZ;
        mismatch=!rt.available||rt.effectiveMode!=expected||
            (p.mode!=2&&(rt.effectiveHz!=(p.mode==1?p.hz:60)||bool(rt.smooth)!=bool(p.interpolate)));
        if(mismatch){
            // Reassert once per second, never run a second solver on this stream.
            if(GetTickCount64()>=retryAfter){sent=false;retryAfter=GetTickCount64()+1000;}
        }else retryAfter=0;
        route="policy";
        return true;
    }
    bool Publish(const StageSwingPolicy& p,StageSwingStats& stats){
        if(std::none_of(std::begin(p.slots),std::end(p.slots),[](auto& v){return v.list;})){
            Close();
            return false;
        }
        auto dll=GetModuleHandleW(L"GakuLocalify.dll");
        localify=dll!=nullptr;
        if(!lease&&retryAfter>GetTickCount64())return false;
        GakuSwingPolicySnapshotV1 snap{1,sizeof(snap)};
        bool provider=control.getSnapshot&&control.getSnapshot(control.context,sizeof(snap),&snap)==GAKU_OK&&snap.providerAvailable;
        if(provider){
            if(solver||legacy||!classic.targets.empty()){Close();localify=dll!=nullptr;}
            if(!(snap.providerCapabilityMask&GAKU_SWING_POLICY_CAP_SLOT_SCOPING))return Fail();
            // Policy v1 cannot express a ceiling. Never substitute fixed catch-up.
            if(p.mode==3){
                auto native=p;
                native.mode=2;native.warm=native.interpolate=0;
                const bool ok=Public(native,stats);
                mismatch=true;
                return ok;
            }
            return Public(p,stats);
        }
        if(lease){Close();localify=dll!=nullptr;}
        GakuSwingPhysicsSnapshotV1 snapshot{1,sizeof(snapshot)};
        bool shared=physics.getSnapshot&&physics.getSnapshot(physics.context,sizeof(snapshot),&snapshot)==GAKU_OK;
        if(!solver&&dll&&(!shared||snapshot.solverCount)){
            auto fn=reinterpret_cast<StageSwingFn>(GetProcAddress(dll,"Z_GakuLocalify_StageSwingV1"));
            if(fn){
                legacy=fn;
                route="legacy";
                if(!legacy(&p,&stats)){
                    if(p.mode!=3)return Fail();
                    auto native=p;
                    native.mode=2;native.warm=native.interpolate=0;
                    if(!legacy(&native,&stats))return Fail();
                    mismatch=true;
                    return true;
                }
                mismatch=!stats.available||(p.mode!=2&&p.interpolate&&!stats.smooth);
                return true;
            }
        }
        if(legacy){Close();localify=dll!=nullptr;}
        if(!physics.getSnapshot){
            if(!available||!GetModuleHandleW(L"lib_burst_generated.dll")||
               !classic.Acquire(BurstEntries()))return Fail();
            StageControl::installed=true;
            route="stage";
            mismatch=p.mode!=2&&p.interpolate&&!Output::Ready();
            return Update(&p,&stats);
        }
        if(!shared||!Targets())return Fail();
        if(!solver){
            if(snapshot.solverCount)return Fail();
            GakuSwingSolverV1 cb{1,sizeof(cb),"GakuStage",nullptr,nullptr,
                GAKU_SWING_TARGET_MASK_BURST|GAKU_SWING_TARGET_MASK_MANAGED,0,Solve};
            if(physics.registerSolver(physics.context,&cb,&solver)!=GAKU_OK)return Fail();
        }
        StageControl::installed=true;
        route="stage";
        mismatch=p.mode!=2&&p.interpolate&&!Output::Ready();
        return Update(&p,&stats);
    }
};
inline Session session;
inline void Shutdown(){
    session.Close();
    for(auto target:acquired)physics.releaseTarget(physics.context,target);
    acquired.clear();
    burstReady=false;
}
}
