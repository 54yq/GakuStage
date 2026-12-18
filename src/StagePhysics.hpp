#pragma once
#include "StageSwing.h"
#include "../include/GakuSwingPolicy.h"
#include "../include/GkJsonLite.hpp"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
namespace GakuStage {
struct StagePhysics {
    int mode{},hz=60,wind{},percent=100;
    bool interpolate=true,warm=true;
    bool Read(const GakuMotion::jsonlite::Value& v){
        mode=v.IntPath("physics",mode);
        hz=v.IntPath("hz",hz);
        wind=v.IntPath("wind",wind);
        percent=v.IntPath("percent",percent);
        interpolate=v.BoolPath("interpolate",interpolate);
        warm=v.BoolPath("warm",warm);
        return mode>=0&&mode<=2&&hz>=15&&hz<=240&&wind>=0&&wind<=2&&percent>=0&&percent<=200;
    }
    std::string Fields()const{
        return R"(,"physics":)"+std::to_string(mode)+R"(,"hz":)"+std::to_string(hz)+
            R"(,"wind":)"+std::to_string(wind)+R"(,"percent":)"+std::to_string(percent)+
            R"(,"interpolate":)"+(interpolate?"true":"false")+R"(,"warm":)"+(warm?"true":"false");
    }
    float Gain()const{return wind==1?0.f:wind==2?percent*.01f:1.f;}
};
struct StagePhysicsLink {
    StageSwingFn send{};
    GakuSwingPolicyServiceV1 service{};
    bool hasService{};
    uint64_t leaseId{};
    uint32_t leaseState{};
    bool hasSubmitted{};
    StageSwingPolicy submittedPolicy{};
    StageSwingPolicy policy{};
    StageSwingStats stats{};
    uint64_t last{},count{},hits{};
    unsigned rate{};
    bool active{};
    bool responding{};

    bool Connected()const{return hasService||send!=nullptr;}

    static uint32_t MapMode(uint32_t mode){
        switch(mode){
            case 0: return GAKU_SWING_POLICY_MODE_AUTO_SMOOTH;
            case 1: return GAKU_SWING_POLICY_MODE_FIXED_HZ;
            case 2: return GAKU_SWING_POLICY_MODE_NATIVE;
            default: return GAKU_SWING_POLICY_MODE_DEFAULT;
        }
    }

    static bool SamePolicy(const StageSwingPolicy& a,const StageSwingPolicy& b){
        if(a.mode!=b.mode||a.hz!=b.hz||a.interpolate!=b.interpolate||a.warm!=b.warm||a.seek!=b.seek)
            return false;
        for(size_t i=0;i<std::size(a.slots);++i){
            if(a.slots[i].list!=b.slots[i].list||a.slots[i].bytes!=b.slots[i].bytes)return false;
            if(a.slots[i].bytes>0&&a.slots[i].bytes<=sizeof(a.slots[i].binding)&&
               std::memcmp(a.slots[i].binding,b.slots[i].binding,a.slots[i].bytes)!=0)
                return false;
        }
        return true;
    }

    void Open(const GakuHostApi* host=nullptr){
        Close();
        if(host&&host->queryService){
            GakuSwingPolicyServiceV1 svc{};
            if(host->queryService(host->hostContext,GAKU_SERVICE_SWING_POLICY,
                                  GAKU_SWING_POLICY_VERSION,sizeof(svc),&svc)==GAKU_OK&&
               svc.abiVersion==GAKU_SWING_POLICY_VERSION&&
               svc.structSize>=sizeof(GakuSwingPolicyServiceV1)&&
               svc.acquireLease&&svc.submitPolicy&&svc.getLeaseState&&
               svc.releaseLease&&svc.getSnapshot&&svc.getRuntimeStats){
                GakuSwingPolicySnapshotV1 snap{};
                snap.abiVersion=GAKU_SWING_POLICY_VERSION;
                snap.structSize=sizeof(snap);
                if(svc.getSnapshot(svc.context,sizeof(snap),&snap)==GAKU_OK&&
                   snap.providerAvailable!=0){
                    uint64_t id=0;
                    uint32_t state=GAKU_SWING_LEASE_NONE;
                    if(svc.acquireLease(svc.context,"GakuStage",GAKU_SWING_POLICY_SCOPE_SLOTS,
                                        GAKU_SWING_POLICY_ACQUIRE_DEFAULT,&id,&state)==GAKU_OK&&id!=0){
                        service=svc;
                        hasService=true;
                        leaseId=id;
                        leaseState=state;
                        return;
                    }
                }
            }
        }
        if(auto h=GetModuleHandleW(L"GakuLocalify.dll"))
            send=reinterpret_cast<StageSwingFn>(GetProcAddress(h,"Z_GakuLocalify_StageSwingV1"));
    }
    void Open(const GakuHostApi& host){Open(&host);}
    void Close(){
        if(hasService){
            if(leaseId&&service.releaseLease)service.releaseLease(service.context,leaseId);
        }else if(send&&active){
            StageSwingPolicy clear;
            send(&clear,nullptr);
        }
        *this={};
    }
    void Publish(){
        if(hasService){
            GakuSwingSlotTargetV1 targets[std::size(policy.slots)]{};
            uint32_t slotCount=0;
            for(const auto& slot:policy.slots){
                if(!slot.list)continue;
                bool dup=false;
                for(uint32_t j=0;j<slotCount;++j){
                    if(targets[j].listKey==slot.list){dup=true;break;}
                }
                if(dup)continue;
                auto& dst=targets[slotCount++];
                dst.abiVersion=GAKU_SWING_POLICY_VERSION;
                dst.structSize=sizeof(GakuSwingSlotTargetV1);
                dst.listKey=slot.list;
                if(slot.bytes>0&&slot.bytes<=sizeof(slot.binding)){
                    dst.bindingData=slot.binding;
                    dst.bindingSize=slot.bytes;
                    dst.bindingKind=GAKU_SWING_BINDING_ACTOR_MANAGE_PROPERTY;
                }else{
                    dst.bindingData=nullptr;
                    dst.bindingSize=0;
                    dst.bindingKind=GAKU_SWING_BINDING_NONE;
                }
            }
            if(slotCount==0){
                if(leaseId&&hasSubmitted){
                    service.releaseLease(service.context,leaseId);
                    leaseId=0;
                    leaseState=GAKU_SWING_LEASE_NONE;
                    hasSubmitted=false;
                }
                active=false;
            }else{
                if(leaseId){
                    uint32_t state=GAKU_SWING_LEASE_NONE;
                    if(service.getLeaseState(service.context,leaseId,&state)==GAKU_OK){
                        leaseState=state;
                        if(state==GAKU_SWING_LEASE_REVOKED){
                            leaseId=0;
                            leaseState=GAKU_SWING_LEASE_NONE;
                            hasSubmitted=false;
                        }
                    }else{
                        leaseId=0;
                        leaseState=GAKU_SWING_LEASE_NONE;
                        hasSubmitted=false;
                    }
                }
                if(!leaseId){
                    uint64_t id=0;
                    uint32_t state=GAKU_SWING_LEASE_NONE;
                    if(service.acquireLease(service.context,"GakuStage",GAKU_SWING_POLICY_SCOPE_SLOTS,
                                            GAKU_SWING_POLICY_ACQUIRE_DEFAULT,&id,&state)==GAKU_OK&&id!=0){
                        leaseId=id;
                        leaseState=state;
                        hasSubmitted=false;
                    }
                }
                if(leaseId){
                    if(!hasSubmitted||!SamePolicy(policy,submittedPolicy)){
                        GakuSwingPolicyRequestV1 req{};
                        req.abiVersion=GAKU_SWING_POLICY_VERSION;
                        req.structSize=sizeof(GakuSwingPolicyRequestV1);
                        req.mode=MapMode(policy.mode);
                        req.targetHz=policy.hz==0?0u:std::clamp<uint32_t>(policy.hz,GAKU_SWING_POLICY_MIN_HZ,GAKU_SWING_POLICY_MAX_HZ);
                        req.policyFlags=GAKU_SWING_POLICY_FLAG_NONE;
                        if(policy.interpolate)req.policyFlags|=GAKU_SWING_POLICY_FLAG_INTERPOLATE;
                        if(policy.warm)req.policyFlags|=GAKU_SWING_POLICY_FLAG_WARM_ON_SEEK;
                        req.warmSteps=0;
                        req.seekGeneration=policy.seek;
                        req.slots=targets;
                        req.slotCount=slotCount;
                        req.reserved=0;
                        const GakuStatus st=service.submitPolicy(service.context,leaseId,&req);
                        if(st==GAKU_OK){
                            hasSubmitted=true;
                            submittedPolicy=policy;
                            active=true;
                        }else{
                            if(st==GAKU_E_UNAVAILABLE){
                                leaseId=0;
                                leaseState=GAKU_SWING_LEASE_NONE;
                                hasSubmitted=false;
                            }
                            active=false;
                        }
                    }else{
                        active=true;
                    }
                }else{
                    active=false;
                }
            }
            GakuSwingRuntimeStatsV1 rt{};
            rt.abiVersion=GAKU_SWING_POLICY_VERSION;
            rt.structSize=sizeof(rt);
            if(service.getRuntimeStats(service.context,sizeof(rt),&rt)==GAKU_OK){
                stats.available=rt.available;
                stats.smooth=rt.smooth;
                stats.bound=rt.boundCount;
                stats.matches=rt.matches;
                stats.steps=rt.steps;
                stats.holds=rt.holds;
                stats.repaired=rt.repaired;
                stats.warmSteps=rt.warmSteps;
                stats.invalid=rt.invalid;
                stats.duplicates=rt.duplicates;
            }else{
                stats={};
            }
        }else if(send){
            active=send(&policy,&stats);
        }else{
            return;
        }
        auto now=GetTickCount64();
        if(!last||now-last>=1000){
            rate=last&&stats.steps>=count?unsigned((stats.steps-count)*1000./double(now-last)+.5):0;
            responding=active&&last&&hits!=stats.matches;
            hits=stats.matches;count=stats.steps;last=now;
        }else if(!active){
            responding=false;
        }
    }
    std::string Status()const{
        return std::string(R"({"service":)")+(active?"true":"false")+
            R"(,"ready":)"+(stats.available?"true":"false")+R"(,"responding":)"+(responding?"true":"false")+
            R"(,"bound":)"+std::to_string(stats.bound)+R"(,"rate":)"+std::to_string(rate)+
            R"(,"smooth":)"+(stats.smooth?"true":"false")+R"(,"steps":)"+std::to_string(stats.steps)+
            R"(,"holds":)"+std::to_string(stats.holds)+R"(,"matches":)"+std::to_string(stats.matches)+
            R"(,"nested":)"+std::to_string(stats.duplicates)+R"(,"repaired":)"+std::to_string(stats.repaired)+R"(,"warmSteps":)"+std::to_string(stats.warmSteps)+"}";
    }
};
}
