#pragma once
#include "../include/GakuCameraAuthority.h"
#include "FreeCameraInputFence.hpp"
#include "WindowSearch.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <string>

namespace GakuStage {

// Camera ownership is per plugin. Only the input/pose pair can be shared:
// the Loader reserves Unity key polling targets for the original owner.
struct StageFreeCamera {
    struct Control {
        uint32_t abiVersion, structSize;
        GakuStatus (*enable)(uint32_t);
        uint32_t (*enabled)();
        uint32_t (*ready)();
        void (*stats)(uint64_t*,uint64_t*,uint64_t*);
    } control{};
    struct Pose {
        uint32_t abiVersion, structSize;
        uint32_t (*sample)(float*,float*,float*,uint32_t*);
        void (*seed)(const float*,const float*,float);
    } pose{};
    GakuCameraServiceV1 camera{};
    GakuCameraAuthorityServiceV1 auth{};
    GakuHookService hooks{};
    GakuLogService log{};
    camera_input::FreeCameraInputApi input;
    camera_input::FreeInputFence fence;
    HWND window{};
    std::atomic_bool inputActive{}, inScene{true}, text{}, active{};
    bool authorityServicePresent{false};
    GakuStatus registerStatus{GAKU_E_UNAVAILABLE};
    bool registered{}, pending{}, ready{}, shared{}, usingShared{}, actorsOwn{};
    uint64_t lease{}, deadline{}, lastTick{};
    uint64_t outputLease{}, outputDeadline{};
    void* outputCamera{};
    bool outputPending{};
    void (*onOutputRelease)(void*, uint32_t){};
    void* outputReleaseContext{};
    int scene{};
    void* leasedCamera{};
    bool reconnecting{};
    uint64_t retryAt{};
    const char* message = "自由视角未启用";
    GakuCameraStateV1 seed{};
    GakuCameraDesiredStateV1 desired{};
    using Vec = std::array<float,3>;
    float yaw{}, pitch{};
    bool lastF{}, lastR{};
    int mode{};
    Vec head{}, lastHead{};
    uint64_t headAt{};
    bool tracked{};

    template<class T> static bool Service(const GakuHostApi& h,const char* name,T& t) {
        T result{};
        if(!h.queryService || h.queryService(h.hostContext,name,1,sizeof(result),&result)!=GAKU_OK ||
           result.abiVersion!=1 || result.structSize<sizeof(result))return false;
        t=result;
        return true;
    }
    void Init(const GakuHostApi& h) {
        if (registered) return;
        authorityServicePresent = false;
        registerStatus = GAKU_E_UNAVAILABLE;
        auth = {};
        Service(h, GAKU_SERVICE_LOG, log);
        Service(h, GAKU_SERVICE_HOOKS, hooks);
        const bool hasCamera = Service(h, GAKU_SERVICE_CAMERA, camera) &&
            camera.isReady && camera.getMainCamera && camera.readState;
        GakuCameraAuthorityServiceV1 queriedAuth{};
        const GakuStatus authQuery = h.queryService
            ? h.queryService(h.hostContext, GAKU_SERVICE_CAMERA_AUTHORITY, 1, sizeof(queriedAuth), &queriedAuth)
            : GAKU_E_UNAVAILABLE;
        if (authQuery != GAKU_E_UNAVAILABLE) authorityServicePresent = true;
        const bool authValid = authQuery == GAKU_OK && queriedAuth.abiVersion == 1 &&
            queriedAuth.structSize >= sizeof(queriedAuth) && queriedAuth.registerProvider &&
            queriedAuth.acquireLease && queriedAuth.getLeaseState && queriedAuth.submitState &&
            queriedAuth.releaseLease && queriedAuth.confirmRelease && queriedAuth.unregisterProvider;
        if (!hasCamera || !authValid) {
            if (authorityServicePresent && log.write) {
                log.write(log.context, GAKU_LOG_WARNING,
                    "[GakuStage] CameraAuthority present but unavailable or incomplete; camera output disabled.");
            }
            return;
        }
        auth = queriedAuth;
        GakuCameraProviderCallbacksV1 cb{1, sizeof(cb), "gakustage", this};
        cb.onReleaseRequested = [](void* p, uint64_t id, uint32_t mode) {
            auto& self = *static_cast<StageFreeCamera*>(p);
            if (!id) return;
            if (id == self.lease) {
                // Synchronous handoff. Never queue a later release against the new owner.
                self.StopInput();
                self.lease = 0;
                self.auth.confirmRelease(self.auth.context, id, GAKU_OK);
                return;
            }
            if (id == self.outputLease) {
                self.outputLease = 0;
                self.outputCamera = nullptr;
                self.outputPending = false;
                self.outputDeadline = 0;
                if (self.onOutputRelease) self.onOutputRelease(self.outputReleaseContext, mode);
                self.auth.confirmRelease(self.auth.context, id, GAKU_OK);
            }
        };
        registerStatus = auth.registerProvider(auth.context, &cb);
        registered = (registerStatus == GAKU_OK);
        if (authorityServicePresent && !registered && log.write) {
            const auto msg = std::string("[GakuStage] CameraAuthority registerProvider failed with status ") +
                std::to_string(registerStatus) + ".";
            log.write(log.context, GAKU_LOG_WARNING, msg.c_str());
        }
    }
    enum class OutputAcquire { Failed = 0, Pending = 1, Active = 2 };
    void SetOutputReleaseHandler(void (*cb)(void*, uint32_t), void* ctx) {
        onOutputRelease = cb;
        outputReleaseContext = ctx;
    }
    OutputAcquire AcquireOutput(void* cam, uint64_t now) {
        if (!authorityServicePresent) return OutputAcquire::Active;
        if (!registered || !auth.acquireLease) return OutputAcquire::Failed;
        if (!cam) return OutputAcquire::Failed;
        if (outputLease && outputCamera != cam) ReleaseOutput();
        if (outputLease) {
            uint32_t state{};
            uint64_t epoch{};
            if (auth.getLeaseState(auth.context, outputLease, &state, &epoch) == GAKU_OK) {
                if (state == GAKU_CAMERA_LEASE_ACTIVE) {
                    outputPending = false;
                    return OutputAcquire::Active;
                }
                if (state == GAKU_CAMERA_LEASE_PENDING) {
                    if (now >= outputDeadline) {
                        ReleaseOutput();
                        return OutputAcquire::Failed;
                    }
                    return OutputAcquire::Pending;
                }
            }
            outputLease = 0;
            outputCamera = nullptr;
            outputPending = false;
            outputDeadline = 0;
        }
        uint32_t state{};
        uint64_t epoch{}, id{};
        constexpr unsigned mask = GAKU_CAMERA_RES_POSE | GAKU_CAMERA_RES_LENS |
            GAKU_CAMERA_RES_FOCUS | GAKU_CAMERA_RES_CINEMACHINE;
        if (auth.acquireLease(auth.context, cam, mask, GAKU_CAMERA_ACQUIRE_REQUEST_HANDOFF,
                &id, &state, &epoch) != GAKU_OK || !id) {
            return OutputAcquire::Failed;
        }
        outputLease = id;
        outputCamera = cam;
        outputDeadline = now + 3000;
        outputPending = (state == GAKU_CAMERA_LEASE_PENDING);
        return state == GAKU_CAMERA_LEASE_ACTIVE ? OutputAcquire::Active : OutputAcquire::Pending;
    }
    void ReleaseOutput(uint32_t mode = GAKU_CAMERA_RELEASE_RESTORE_NATIVE) {
        const auto id = outputLease;
        outputLease = 0;
        outputCamera = nullptr;
        outputPending = false;
        outputDeadline = 0;
        if (id && auth.releaseLease) auth.releaseLease(auth.context, id, mode);
    }
    void Runtime(const GakuHostApi& h) {
        Init(h);
        shared=Service(h,"gakuactors.camera-core-pose",pose) && pose.sample && pose.seed &&
            Service(h,"gakuactors.camera-core",control) && control.enable && control.enabled && control.ready;
        input.log=log;
        if(!shared)fence.Configure(&input,hooks,&inputActive,&inScene,&text);
    }
    bool ActorsOwn() const {
        GakuCameraAuthoritySnapshotV1 s{1,sizeof(s)};
        return auth.getSnapshot && auth.getSnapshot(auth.context,sizeof(s),&s)==GAKU_OK &&
            (std::strncmp(s.activeOwnerId,"gakuactors",sizeof(s.activeOwnerId))==0 ||
             std::strncmp(s.pendingOwnerId,"gakuactors",sizeof(s.pendingOwnerId))==0);
    }
    bool Read(void* cam,GakuCameraStateV1& value)const{
        value={1,sizeof(value)};
        return cam && camera.readState && camera.readState(camera.context,cam,sizeof(value),&value)==GAKU_OK &&
            std::isfinite(value.fov) && value.fov>0 && value.fov<180;
    }
    void StopInput(){
        active=false;
        if(usingShared)control.enable(0);
        usingShared=false;
        inputActive=false;
        if(fence.HasLease())fence.Release();
        window=nullptr;
    }
    void Close(const char* reason="自由视角已关闭"){
        const auto id=lease;
        lease=0;
        StopInput();
        pending=false;
        scene=0;
        leasedCamera=nullptr;
        reconnecting=false;
        if(id)auth.releaseLease(auth.context,id,GAKU_CAMERA_RELEASE_RESTORE_NATIVE);
        if(log.write && id)log.write(log.context,GAKU_LOG_INFO,reason);
        message=reason;
    }
    void Shutdown(){
        ReleaseOutput();
        Close();
        if(registered)auth.unregisterProvider(auth.context);
        registered=false;
        authorityServicePresent=false;
        registerStatus=GAKU_E_UNAVAILABLE;
        auth={};
    }
    void ResetPose(){
        const auto* q=seed.rotation;
        yaw=std::atan2(2*(q[0]*q[2]+q[3]*q[1]),1-2*(q[0]*q[0]+q[1]*q[1]));
        pitch=std::asin(std::clamp(2*(q[3]*q[0]-q[1]*q[2]),-1.f,1.f));
        std::copy_n(seed.position,3,desired.position);
        std::copy_n(q,4,desired.rotation);
        desired.fov=seed.fov;
        mode=0;
        tracked=false;
    }
    // Standalone Stage: Unity uses +Z forward and a vertical field of view.
    template<class Key> void Move(Key key,float dt,uint64_t now){
        bool f=key('F'), r=key('R');
        if(r&&!lastR)ResetPose();
        if(f&&!lastF){ mode=(mode+1)%3; tracked=false; }
        lastR=r; lastF=f;
        auto axis=[&](int a,int b){return float(int(key(a))-int(key(b)));};
        const float turn=1.5f*dt;
        float dy=axis(VK_RIGHT,VK_LEFT)*turn, dp=axis(VK_DOWN,VK_UP)*turn;
        yaw+=dy;
        pitch=std::clamp(pitch+dp,-1.565f,1.565f);
        const float sy=std::sin(yaw),cy=std::cos(yaw),sp=std::sin(pitch),cp=std::cos(pitch);
        if(dy || dp){
            const float a=std::sin(yaw/2),b=std::cos(yaw/2),c=std::sin(pitch/2),d=std::cos(pitch/2);
            auto* q=desired.rotation;
            q[0]=b*c; q[1]=a*d; q[2]=-a*c; q[3]=b*d;
        }
        const float speed=dt*(key(VK_SHIFT)?4.f:1.4f);
        const float forward=axis('W','S')*speed,right=axis('D','A')*speed;
        auto* pos=desired.position;
        pos[0]+=forward*sy*cp+right*cy;
        pos[1]+=axis(VK_SPACE,VK_CONTROL)*speed-forward*sp;
        pos[2]+=forward*cy*cp-right*sy;
        desired.fov=std::clamp(desired.fov+axis('Q','E')*50.f*dt,1.f,179.f);
        desired.stateFlags=0;
        if(mode && headAt && now-headAt<300){
            if(mode==1 && tracked)for(int i=0;i<3;++i)pos[i]+=head[i]-lastHead[i];
            if(mode==2){
                pos[0]=head[0]+.16f*sy*cp; pos[1]=head[1]+.06f-.16f*sp; pos[2]=head[2]+.16f*cy*cp;
                desired.stateFlags=GAKU_CAMERA_STATE_HAS_CLIP;
            }
            tracked=true;
            lastHead=head;
        }else tracked=false;
    }
    bool Submit(uint64_t now){
        if(usingShared){
            uint32_t kind{};
            if(!control.enabled() || !control.ready() ||
                !pose.sample(desired.position,desired.rotation,&desired.fov,&kind))return false;
            desired.stateFlags=kind==1?GAKU_CAMERA_STATE_HAS_CLIP:0;
        }else if(window && GetForegroundWindow()==window){
            Move([](int k){return (GetAsyncKeyState(k)&0x8000)!=0;},std::min(.05f,float(now-lastTick)/1000.f),now);
        }
        lastTick=now;
        return auth.submitState(auth.context,lease,&desired)==GAKU_OK;
    }
    bool StartInput(uint64_t now){
        desired={1,sizeof(desired)};
        desired.resourceMask=GAKU_CAMERA_RES_POSE|GAKU_CAMERA_RES_LENS;
        desired.suppressMask=GAKU_CAMERA_RES_FOCUS|GAKU_CAMERA_RES_CINEMACHINE;
        desired.nearClipPlane=.001f; desired.farClipPlane=1000.f;
        lastTick=now;
        if(shared && control.enable(1)==GAKU_OK){
            usingShared=true;
            pose.seed(seed.position,seed.rotation,seed.fov);
        }else{
            window=camera_input::FindOwnUnityWindow();
            if(!window || !input.Resolve(GetModuleHandleW(L"GameAssembly.dll")))return false;
            fence.Configure(&input,hooks,&inputActive,&inScene,&text);
            if(!fence.Install(window))return false;
            inputActive=true;
            ResetPose();
            lastF=lastR=false;
            headAt=0;
        }
        return Submit(now);
    }
    void Begin(int owner,uint64_t now,bool captured,bool automatic=false){
        if(!ready){message="当前场景相机未就绪";return;}
        void* cam=nullptr;
        if(camera.getMainCamera(camera.context,&cam)!=GAKU_OK || !cam ||
            (!captured&&!Read(cam,seed))){message="无法读取当前镜头";return;}
        uint32_t state{};uint64_t epoch{},id{};
        constexpr unsigned mask=GAKU_CAMERA_RES_POSE|GAKU_CAMERA_RES_LENS|GAKU_CAMERA_RES_FOCUS|GAKU_CAMERA_RES_CINEMACHINE;
        if(auth.acquireLease(auth.context,cam,mask,automatic?GAKU_CAMERA_ACQUIRE_DEFAULT:GAKU_CAMERA_ACQUIRE_REQUEST_HANDOFF,&id,&state,&epoch)!=GAKU_OK||!id){
            message="无法取得相机控制权";return;
        }
        lease=id;
        scene=owner;
        leasedCamera=cam;
        deadline=now+3000;
        pending=true;
        message="正在接管相机";
    }
    void Tick(int owner,uint64_t now){
        // Scene handles are optional. The live camera determines availability.
        void* current=nullptr;
        ready=registered && camera.isReady(camera.context) &&
            camera.getMainCamera(camera.context,&current)==GAKU_OK && current;
        actorsOwn=registered && ActorsOwn();
        // Only resume after a scene/camera replacement. Never reclaim a yielded lease.
        if(!lease && leasedCamera){Close("自由视角已让出相机控制权");return;}
        if(lease){
            if(!ready || (owner && scene && owner!=scene) || current!=leasedCamera){
                Close("等待新场景相机就绪");
                reconnecting=true;
                retryAt=now+200;
                return;
            }
            if(owner)scene=owner;
        }
        if(!lease){
            if(!reconnecting || !ready || now<retryAt)return;
            if(actorsOwn){Close("自由视角已让出相机控制权");return;}
            retryAt=now+400;
            if(!Read(current,seed))return;
            reconnecting=false;
            Begin(owner,now,true,true);
            if(!lease)return;
        }
        uint32_t state{};uint64_t epoch{};
        if(auth.getLeaseState(auth.context,lease,&state,&epoch)!=GAKU_OK ||
           (state!=GAKU_CAMERA_LEASE_ACTIVE && state!=GAKU_CAMERA_LEASE_PENDING)){
            Close("自由视角已让出相机控制权");return;
        }
        if(state==GAKU_CAMERA_LEASE_PENDING){
            if(now>=deadline)Close("相机交接超时");
            return;
        }
        if(pending){
            pending=false;
            if(!StartInput(now)){Close("自由视角输入或首帧提交失败");return;}
            active=true;
            message="自由视角已开启";
            if(log.write)log.write(log.context,GAKU_LOG_INFO,usingShared?
                "[GakuStage] Free camera active (shared input)":"[GakuStage] Free camera active (standalone)");
        }else if(!Submit(now))Close("自由视角更新失败");
    }
};
}
