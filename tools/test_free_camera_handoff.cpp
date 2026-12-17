#include "StageFreeCamera.hpp"
#include "EngineLiveTransport.hpp"
#include "FreeCamera.hpp"
#include <cassert>
#include <iostream>

using Stage=GakuStage::StageFreeCamera;
struct Client {GakuCameraProviderCallbacksV1 cb{};};
static Client stage,actors;
static Client* owner{};
static uint64_t serial{};
static uint32_t keys{};
static int handoffs{};
static float x=1;
static bool both=true;
static bool cameraPresent=true;
static bool deferGrant=false;
static GakuStatus Query(void* ctx,const char* name,uint32_t,uint32_t size,void* out){
    std::string n=name;
    if(n==GAKU_SERVICE_CAMERA){
        GakuCameraServiceV1 c{1,sizeof(c),ctx};
        c.isReady=[](void*){return 1u;};
        c.getMainCamera=[](void*,void** v){*v=cameraPresent?&stage:nullptr;return GAKU_OK;};
        c.readState=[](void*,void*,uint32_t,GakuCameraStateV1* s){
            s->rotation[3]=1;s->position[0]=x;s->fov=52;return GAKU_OK;
        };
        assert(size==sizeof(c));memcpy(out,&c,size);return GAKU_OK;
    }
    if(n==GAKU_SERVICE_CAMERA_AUTHORITY){
        GakuCameraAuthorityServiceV1 a{1,sizeof(a),ctx};
        a.registerProvider=[](void* p,const GakuCameraProviderCallbacksV1* cb){
            static_cast<Client*>(p)->cb=*cb;return GAKU_OK;
        };
        a.unregisterProvider=[](void* p){static_cast<Client*>(p)->cb={};return GAKU_OK;};
        a.acquireLease=[](void* p,void*,uint32_t,uint32_t flags,uint64_t* id,uint32_t* state,uint64_t* ep){
            if(owner){
                assert(owner!=p && (flags&GAKU_CAMERA_ACQUIRE_REQUEST_HANDOFF));
                owner->cb.onReleaseRequested(owner->cb.userData,serial,GAKU_CAMERA_RELEASE_HANDOFF);
                assert(!owner && !keys);++handoffs;
            }
            owner=static_cast<Client*>(p);*ep=*id=++serial;*state=GAKU_CAMERA_LEASE_ACTIVE;return GAKU_OK;
        };
        a.getLeaseState=[](void* p,uint64_t id,uint32_t* state,uint64_t* ep){
            assert(id==serial && owner==p);*ep=id;*state=deferGrant?GAKU_CAMERA_LEASE_PENDING:GAKU_CAMERA_LEASE_ACTIVE;return GAKU_OK;
        };
        a.confirmRelease=[](void* p,uint64_t id,GakuStatus result){
            assert(owner==p && id==serial && result==GAKU_OK && !keys);owner=nullptr;return GAKU_OK;
        };
        a.releaseLease=[](void* p,uint64_t id,uint32_t){
            assert(p==owner && id==serial && !keys);owner=nullptr;return GAKU_OK;
        };
        a.submitState=[](void* p,uint64_t id,const GakuCameraDesiredStateV1* desired){
            assert(p==owner && id==serial && keys && desired->fov==52 && desired->position[0]==x);return GAKU_OK;
        };
        a.getSnapshot=[](void*,uint32_t,GakuCameraAuthoritySnapshotV1* s){
            if(owner)strcpy_s(s->activeOwnerId,owner->cb.providerId);
            return GAKU_OK;
        };
        assert(size==sizeof(a));memcpy(out,&a,size);return GAKU_OK;
    }
    if(!both)return GAKU_E_UNAVAILABLE;
    if(n=="gakuactors.camera-core"){
        Stage::Control c{1,sizeof(c),[](uint32_t k){assert(keys!=k);keys=k;return GAKU_OK;},
            [](){return keys;},[](){return keys;},[](uint64_t*,uint64_t*,uint64_t*){}};
        assert(size==sizeof(c));memcpy(out,&c,size);return GAKU_OK;
    }
    if(n=="gakuactors.camera-core-pose"){
        Stage::Pose pose{1,sizeof(pose),[](float* p,float* q,float* f,uint32_t* mode){
            p[0]=x;q[3]=1;*f=52;*mode=0;return 1u;
        },[](const float* p,const float*,float f){assert(p[0]==x && f==52);}};
        assert(size==sizeof(pose));memcpy(out,&pose,size);return GAKU_OK;
    }
    return GAKU_E_UNAVAILABLE;
}
int main(){
    GakuHostApi hs{1,sizeof(hs),&stage,Query}, ha{1,sizeof(ha),&actors,Query};
    GakuMainThreadService main{1,sizeof(main),nullptr,nullptr,[](void*){return 1u;}};
    Stage s;
    GakuActors::FreeCamera a;
    a.Configure(nullptr,{},main);
    a.PrewarmAuthority(ha);
    s.Init(hs); s.Runtime(hs);s.Tick(5,1);
    assert(s.ready && s.shared);
    s.Tick(0,1);
    assert(s.ready);
    s.Begin(0,1,false);s.Tick(0,1);
    assert(s.active && owner==&stage);
    s.Tick(-296882,2);s.Tick(0,3);
    assert(s.active && s.scene==-296882);
    cameraPresent=false;
    s.Tick(0,4);
    assert(!s.ready && !s.active && !owner && !keys && s.reconnecting);
    cameraPresent=true;
    s.Tick(0,205);
    assert(s.ready && s.active && owner==&stage);
    s.Close();s.Tick(5,1);
    bool pending=false;
    for(int i=0;i<50;i++){
        ++x;
        s.Begin(5,2,false);s.Tick(5,2);
        assert(s.active && owner==&stage && !a.Active() && !a.ProviderActive(ha));
        a.DisableFromUser(ha);a.TickAuthority();
        assert(keys && !s.actorsOwn);
        ++x;
        assert(a.BeginAuthorityEnable(ha,pending)&&!pending);
        s.Tick(5,3);
        assert(owner==&actors && keys && a.Active() && !s.active && s.actorsOwn);
        s.Close();
        assert(owner==&actors && keys);
    }
    assert(handoffs==99);
    // Actors owns the camera. An authored mount must never enable Stage input.
    s.ReturnToPreset(5,4);
    assert(!s.SuspendsPreset() && !owner && !keys && !a.Active());
    assert(a.BeginAuthorityEnable(ha,pending)&&!pending);
    s.Tick(5,5);
    deferGrant=true;
    s.ReturnToPreset(5,6);
    assert(!keys && s.pending && s.yieldingToPreset && !s.active);
    deferGrant=false;
    s.Tick(5,7);
    assert(!keys && !owner && !s.SuspendsPreset());
    s.Begin(5,8,false);
    s.ReturnToPreset(5,9);
    assert(!s.SuspendsPreset() && !owner && !keys);
    s.Begin(5,10,false);s.Tick(5,10);s.Tick(6,11);
    assert(s.reconnecting);
    s.ReturnToPreset(6,12);s.Tick(6,500);
    assert(!s.SuspendsPreset() && !owner && !keys);
    using Preview=GakuStage::LivePrerender;
    using Phase=Preview::Phase;
    for(unsigned movies:{0u,1u,3u,8u}){
        for(auto interrupt:{Phase::Loading,Phase::Warm,Phase::Film,Phase::Rewind}){
            if(!movies && interrupt==Phase::Film)continue;
            Preview pre;pre.Begin(0);
            bool triggered=false;
            for(unsigned frame=1;frame<100 && pre.Pending();++frame){
                if(!triggered && pre.phase==interrupt){
                    s.Begin(5,frame,false);s.Tick(5,frame);
                    assert(s.active && keys);
                    triggered=true;
                }
                if(s.SuspendsPreset())s.ReturnToPreset(5,frame);
                assert(!owner && !keys && !s.SuspendsPreset());
                pre.ObserveOutput(frame,frame,true);
                pre.Step(frame,true,!s.SuspendsPreset(),true,false,movies);
            }
            assert(triggered && pre.phase==Phase::Ready);
        }
    }
    s.Begin(5,501,false);s.Tick(5,501);
    assert(s.active && keys);
    s.Close();
    puts("PASS: Live takeover, pending, reconnect, all prerender phases and free re-entry");
    a.Disable();assert(!keys && !owner);
    a.Shutdown();
    s.Begin(5,4,false);s.Tick(5,4);s.Tick(6,5);
    assert(!keys && !owner && !s.active);
    s.Shutdown();
    both=false;
    Stage single;
    single.Init(hs);single.Runtime(hs);single.Tick(7,1);
    assert(single.ready && !single.shared);
    single.Begin(7,1,false);
    assert(owner==&stage && single.pending);
    single.ResetPose();
    single.Move([](int key){return key=='W'||key==VK_SPACE||key=='E';},.05f,10);
    assert(single.desired.position[2]>0 && single.desired.position[1]>0 && single.desired.fov<52);
    single.Move([](int key){return key==VK_RIGHT;},.05f,20);
    assert(single.desired.rotation[1]>0);
    single.Shutdown();
    assert(!owner);
    std::cout<<"PASS: 99 direct handoffs, stale close, scene change, standalone acquisition and controls\n";
}
