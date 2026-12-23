#include "../src/StagePhysics.hpp"
#include <cassert>
#include <cstdio>
using namespace GakuStage::Swing;

struct Rig {
    UnsafeListHead *dynamic{},*chain{},*breast{};
    float time{};
    unsigned char binding[4]{};
};
static int calls, releases, submissions, removals;
static bool busy,provider,revoked;
static void Original(void* ctx){
    auto& r=*static_cast<Rig*>(ctx);
    assert(r.binding[1]==1);
    ++calls;
    ++*r.dynamic->ptr;
    r.time+=1.f/120;
}
int main(int argc,char** argv){
    if(argc>1){
        auto module=LoadLibraryExA(argv[1],nullptr,DONT_RESOLVE_DLL_REFERENCES);
        assert(module);
        auto targets=FindBurstTargets().processAnimation;
        printf("Offline Burst entry count %zu\n",targets.size());
        assert(!targets.empty()&&targets.size()<=Classic::limit);
        FreeLibrary(module);
    }
    unsigned char bone{};
    UnsafeListHead list{&bone,1,1};
    Rig r{&list};
    layout={0,0,8,16,24,1,1,1};
    StageControl::offset=offsetof(Rig,binding);
    StageControl::bytes=4;
    StageControl::validOffset=1;
    available=true;
    managedTarget=&r;
    getDeltaTime=[](void*){return 1.f/120;};
    physics.acquireTarget=[](void*,const GakuSwingTargetDescV1*){return GAKU_OK;};
    physics.releaseTarget=[](void*,void*){return GAKU_OK;};
    physics.registerSolver=[](void*,const GakuSwingSolverV1* s,uint64_t* id){
        assert(s->onProcessAnimation==Solve);*id=7;return GAKU_OK;};
    physics.unregisterSolver=[](void*,uint64_t){++removals;return GAKU_OK;};
    physics.getSnapshot=[](void*,uint32_t,GakuSwingPhysicsSnapshotV1* out){
        out->solverCount=busy;return GAKU_OK;};
    StageSwingStats stats{};
    StageSwingPolicy p{};
    p.slots[0]={&list,4,{0,1}};
    p.hz=144;
    p.interpolate=0;
    assert(session.Publish(p,stats)&&session.solver&&stats.available);
    for(int i=0;i<121;i++)Enter(&r,&r,Original,&r);
    assert(!r.binding[1]&&bone==61&&StageControl::holds==60);
    ++p.seek;
    assert(session.Publish(p,stats));
    int before=calls;
    Enter(&r,&r,Original,&r);
    assert(calls==before+4&&StageControl::warmSteps==3);
    p.mode=2;
    session.Publish(p,stats);
    Enter(&r,&r,Original,&r);
    assert(calls==before+5&&!r.binding[1]);
    auto prevSteps=StageControl::steps.load();
    getDeltaTime=[](void*){return 1.f/30;};
    before=calls;
    for(int i=0;i<30;++i)Enter(&r,&r,Original,&r);
    assert(calls==before+30&&StageControl::steps==prevSteps&&!r.binding[1]);
    p.mode=3;p.warm=1;++p.seek;
    assert(session.Publish(p,stats));
    before=calls;
    for(int i=0;i<30;++i)Enter(&r,&r,Original,&r);
    assert(calls==before+30&&StageControl::steps==prevSteps+30&&StageControl::warmSteps==3);
    getDeltaTime=[](void*){return 1.f/120;};
    for(int i=0;i<120;++i)Enter(&r,&r,Original,&r);
    assert(StageControl::steps==prevSteps+90);
    p.seek=1;
    Rig other{&list};
    UnsafeListHead second{&bone,1,1};
    other.dynamic=&second;
    Enter(&other,&other,[](void* c){assert(!static_cast<Rig*>(c)->binding[1]);},&other);
    session.Close();
    assert(removals==1&&!StageControl::keys[0]);
    busy=true;
    assert(!session.Publish(p,stats)&&!session.solver);
    session.retryAfter=0;
    control.getSnapshot=[](void*,uint32_t,GakuSwingPolicySnapshotV1* s){
        s->providerAvailable=provider;s->providerCapabilityMask=0xff;return GAKU_OK;};
    control.acquireLease=[](void*,const char*,uint32_t scope,uint32_t flags,uint64_t* id,uint32_t* state){
        assert(scope==GAKU_SWING_POLICY_SCOPE_SLOTS&&flags==GAKU_SWING_POLICY_ACQUIRE_EXCLUSIVE);
        *id=8;*state=GAKU_SWING_LEASE_ACTIVE;return GAKU_OK;};
    control.getLeaseState=[](void*,uint64_t,uint32_t* state){
        *state=revoked?GAKU_SWING_LEASE_REVOKED:GAKU_SWING_LEASE_ACTIVE;return GAKU_OK;};
    control.releaseLease=[](void*,uint64_t){++releases;return GAKU_OK;};
    control.submitPolicy=[](void*,uint64_t,const GakuSwingPolicyRequestV1* req){
        assert(req->mode==GAKU_SWING_POLICY_MODE_FIXED_HZ&&req->targetHz==60);
        assert(req->slotCount==1&&req->warmSteps==3&&req->seekGeneration==1);
        assert(req->policyFlags==GAKU_SWING_POLICY_FLAG_WARM_ON_SEEK);
        ++submissions;return GAKU_OK;};
    control.getRuntimeStats=[](void*,uint32_t,GakuSwingRuntimeStatsV1* s){
        s->available=1;s->effectiveMode=GAKU_SWING_POLICY_MODE_FIXED_HZ;
        s->effectiveHz=60;return GAKU_OK;};
    physics.registerPoseInjector=[](void*,const GakuSwingPoseInjectorV1*,uint64_t* id){*id=9;return GAKU_OK;};
    physics.unregisterPoseInjector=[](void*,uint64_t){++removals;return GAKU_OK;};
    provider=true;
    p.mode=0;
    p.slots[1]=p.slots[0];
    assert(session.Publish(p,stats)&&session.Publish(p,stats)&&submissions==1);
    assert(!session.mismatch);
    Before(nullptr,nullptr,&r,nullptr,0,0);
    Before(nullptr,nullptr,&r,nullptr,0,0);
    After(nullptr,nullptr,&r,nullptr,0);
    assert(r.binding[1]);
    After(nullptr,nullptr,&r,nullptr,0);
    assert(!r.binding[1]);
    revoked=true;
    assert(session.Publish(p,stats)&&submissions==2);
    revoked=false;
    control.getRuntimeStats=[](void*,uint32_t,GakuSwingRuntimeStatsV1* s){
        s->available=1;s->effectiveMode=GAKU_SWING_POLICY_MODE_CONTINUOUS;return GAKU_OK;};
    assert(session.Publish(p,stats)&&session.mismatch&&!session.sent);
    assert(session.Publish(p,stats)&&submissions==3&&session.mismatch);
    session.Publish({},stats);
    assert(!session.lease&&releases==2&&removals==2&&!StageControl::keys[0]);
    Shutdown();
    hooks.acquireBatch=[](void*,uint32_t n,const GakuHookRequest* req){
        assert(n==2&&req[0].detour!=req[1].detour);
        return busy?GAKU_E_CONFLICT:GAKU_OK;};
    hooks.release=[](void*,void*){++removals;return GAKU_OK;};
    assert(!classic.Acquire({&list})&&classic.targets.empty());
    busy=false;
    assert(classic.Acquire({&list})&&classic.targets.size()==2);
    Classic::originals[0]=reinterpret_cast<void*>(+[](void* job,void*){Original(job);});
    Classic::originals[Classic::limit]=reinterpret_cast<void*>(+[](void* job,void* stream,void* method){
        assert(method==stream);
        Classic::Burst<0>(job,stream);
    });
    p.mode=1;p.hz=120;p.seek=0;
    Update(&p,nullptr);
    before=calls;
    Classic::Managed(&r,&list,&list);
    // The method pointer is forwarded unmodified. The inner Burst call
    // must reach the original once, without scheduling another step.
    assert(calls==before+1&&StageControl::duplicates==1&&!r.binding[1]);
    session.Close();
    classic.Release();
    assert(removals==4);
    auto path=std::filesystem::temp_directory_path()/("swing-poll-"+std::to_string(GetCurrentProcessId())+".json");
    GakuStage::SwingConfigMonitor monitor;
    monitor.file=path;
    std::ofstream(path)<<R"({"fixSwingPhysicsFramerate":true,"swingSolverMode":0})";
    monitor.Poll(true,1);
    assert(monitor.fix==1&&monitor.revision==1);
    std::ofstream(path)<<R"({"fixSwingPhysicsFramerate":true,"swingSolverMode":1})";
    monitor.Poll(true,100);
    assert(monitor.revision==1);
    monitor.Poll(true,1001);
    assert(monitor.revision==2&&monitor.solver==1);
    std::filesystem::remove(path);
    puts("standalone / actor isolation / scoped binding / seek / provider / release OK");
}
