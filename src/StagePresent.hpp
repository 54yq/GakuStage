#pragma once
#include "StageWindowCapture.hpp"
#include "../include/GakuFinalFrame.h"
#include "../include/GakuScreenshot.h"
#include <atomic>
#include <future>
#include <mutex>

namespace GakuStage {
// Loader retains the reservation and original trampoline for this exact
// owner/detour pair. Do not republish a pointer still used by in-flight calls.
inline bool ReacquireCaptureHook(const GakuHookService& hooks,void* address,void* detour,void* original){
    void* renewed{};
    if(hooks.acquire(hooks.context,address,detour,&renewed)!=GAKU_OK)return false;
    if(renewed==original)return true;
    hooks.release(hooks.context,address);
    return false;
}

// Private capture endpoint. Only the loader arbitrates ownership of Present.
// No external plugin registry lookup, shared tokens or borrowed service lifetime.
class StagePresent {
    using Texture=ID3D11Texture2D;
    using Present=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
    inline static Present original{};
    GakuHookService hooks{};
    void* target{};
    void* reserved{};
    std::mutex lock;
    std::atomic<bool> listening{};
    HWND window{};
    void* owner{};
    GakuFinalFrameFn callback{};
    uint64_t token{},armedAt{};
    unsigned w{},h{};
    std::vector<uint8_t> rgba;
    bool ready{},failed{};
    std::future<std::vector<uint8_t>> fallback;
    std::atomic<bool> cancel{};

    static HRESULT STDMETHODCALLTYPE Dispatch(IDXGISwapChain* chain,UINT interval,UINT flags){
        auto& self=Instance();
        if(!(flags&DXGI_PRESENT_TEST) && self.listening.load()){
            std::lock_guard guard(self.lock);
            DXGI_SWAP_CHAIN_DESC d{};
            winrt::com_ptr<Texture> frame;
            if(self.listening && SUCCEEDED(chain->GetDesc(&d)) && d.OutputWindow==self.window &&
               SUCCEEDED(chain->GetBuffer(0,__uuidof(Texture),frame.put_void()))){
                if(self.callback)self.callback(self.owner,frame.get());
                else if(self.token){
                    self.listening=false;
                    self.ready=self.Read(frame.get());
                    self.failed=!self.ready;
                }
            }
        }
        return original(chain,interval,flags);
    }
    bool Ensure(const GakuHostApi& host){
        if(target)return true;
        if(!host.queryService || host.queryService(host.hostContext,GAKU_SERVICE_HOOKS,1,sizeof(hooks),&hooks)!=GAKU_OK ||
           !hooks.acquire || !hooks.release)return false;
        if(reserved){
            if(!ReacquireCaptureHook(hooks,reserved,reinterpret_cast<void*>(&Dispatch),
                                     reinterpret_cast<void*>(original)))return false;
            target=reserved;
            return true;
        }
        // Resolve the DXGI entry point without touching the game's device or window.
        HWND dummy=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,8,8,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!dummy)return false;
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount=1;desc.OutputWindow=dummy;desc.Windowed=TRUE;desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        winrt::com_ptr<IDXGISwapChain> chain;
        winrt::com_ptr<ID3D11Device> device;
        auto hr=D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,&desc,chain.put(),device.put(),nullptr,nullptr);
        void* address=SUCCEEDED(hr)?(*reinterpret_cast<void***>(chain.get()))[8]:nullptr;
        chain=nullptr;device=nullptr;DestroyWindow(dummy);
        if(!address || hooks.acquire(hooks.context,address,reinterpret_cast<void*>(&Dispatch),
                reinterpret_cast<void**>(&original))!=GAKU_OK || !original)return false;
        target=reserved=address;
        return true;
    }
    static void Convert(uint8_t* dst,const uint8_t* src,size_t count,bool bgra){
        for(size_t i=0;i<count;++i,src+=4,dst+=4){
            const auto r=src[bgra?2:0],b=src[bgra?0:2];
            dst[0]=r;dst[1]=src[1];dst[2]=b;dst[3]=255;
        }
    }
    bool Read(Texture* frame) noexcept {
        D3D11_TEXTURE2D_DESC d{};frame->GetDesc(&d);
        if(d.Width!=w || d.Height!=h || d.SampleDesc.Count!=1)return false;
        const bool bgra=d.Format==DXGI_FORMAT_B8G8R8A8_UNORM || d.Format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        if(!bgra && d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM && d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)return false;
        winrt::com_ptr<ID3D11Device> dev;frame->GetDevice(dev.put());
        winrt::com_ptr<ID3D11DeviceContext> ctx;dev->GetImmediateContext(ctx.put());
        d.Usage=D3D11_USAGE_STAGING;d.BindFlags=d.MiscFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        winrt::com_ptr<Texture> copy;
        if(FAILED(dev->CreateTexture2D(&d,nullptr,copy.put())))return false;
        ctx->CopyResource(copy.get(),frame);
        D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(ctx->Map(copy.get(),0,D3D11_MAP_READ,0,&map)))return false;
        for(unsigned y=0;y<h;++y)Convert(rgba.data()+size_t(y)*w*4,static_cast<uint8_t*>(map.pData)+size_t(y)*map.RowPitch,w,bgra);
        ctx->Unmap(copy.get(),0);
        return true;
    }
    void StartWindow(){
        listening=false;cancel=false;
        fallback=std::async(std::launch::async,[this,hwnd=window,x=w,y=h]{
            StageWindowCapture capture;
            capture.Start(hwnd,x,y);
            std::vector<uint8_t> data(size_t(x)*y*4);
            const auto stop=GetTickCount64()+2200;
            while(!cancel && GetTickCount64()<stop){
                if(capture.Read(x,y,[&](int64_t){return data.data();})){
                    Convert(data.data(),data.data(),size_t(x)*y,true);
                    return data;
                }
                Sleep(3);
            }
            return std::vector<uint8_t>{};
        });
    }
    void Clear(){
        listening=false;token=0;ready=failed=false;
        if(fallback.valid()){cancel=true;fallback.wait();fallback={};}
        std::vector<uint8_t>().swap(rgba);
    }
    static GakuStatus Arm(void*,uint64_t id,uint32_t width,uint32_t height,uint32_t format){
        auto& s=Instance();std::lock_guard guard(s.lock);
        if(!id || s.owner || s.token || format!=GAKU_PIXEL_RGBA8_SRGB_TOPDOWN ||
           !width || !height || uint64_t(width)*height>33554432)return GAKU_E_UNAVAILABLE;
        try{
            s.window=camera_input::FindOwnUnityWindow();
            if(!s.window)return GAKU_E_UNAVAILABLE;
            s.token=id;s.w=width;s.h=height;s.armedAt=GetTickCount64();
            if(s.target){s.rgba.resize(size_t(width)*height*4);s.listening=true;}
            else s.StartWindow();
            return GAKU_OK;
        }catch(...){s.Clear();return GAKU_E_UNAVAILABLE;}
    }
    static GakuStatus Consume(void*,uint64_t* id,void* dst,size_t capacity,GakuScreenshotFrameInfoV1* info,char*,uint32_t){
        auto& s=Instance();std::lock_guard guard(s.lock);
        *id=0;
        if(!s.token)return GAKU_E_UNAVAILABLE;
        try{
            if(s.failed || (s.listening && GetTickCount64()-s.armedAt>650)){
                s.failed=false;s.StartWindow();
            }
            if(s.fallback.valid()){
                if(s.fallback.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return GAKU_OK;
                s.rgba=s.fallback.get();s.ready=true;
            }
            if(!s.ready)return GAKU_OK;
            if(s.rgba.size()!=size_t(s.w)*s.h*4 || capacity<s.rgba.size()){s.Clear();return GAKU_E_UNAVAILABLE;}
            memcpy(dst,s.rgba.data(),s.rgba.size());
            *id=s.token;info->width=s.w;info->height=s.h;info->rowPitch=s.w*4;
            s.Clear();return GAKU_OK;
        }catch(...){s.Clear();return GAKU_E_UNAVAILABLE;}
    }
public:
    static StagePresent& Instance(){static StagePresent value;return value;}
    static bool Capture(const GakuHostApi& host,GakuScreenshotServiceV1& api){
        auto& s=Instance();
        if(!s.token)s.Ensure(host);
        api={};api.context=&s;api.structSize=sizeof(api);api.abiVersion=1;
        api.getCapabilities=[](void*,GakuScreenshotCapabilitiesV1* c)->GakuStatus{
            StageWindowCapture::PhysicalPixels scope;
            auto hwnd=camera_input::FindOwnUnityWindow();RECT r{};
            if(!hwnd || IsIconic(hwnd) || !GetClientRect(hwnd,&r))return GAKU_E_UNAVAILABLE;
            c->windowWidth=r.right;c->windowHeight=r.bottom;c->runtimeReady=1;return GAKU_OK;
        };
        api.armPresentCapture=Arm;api.consumePresentCapture=Consume;
        api.cancelPresentCapture=[](void*)->GakuStatus{
            auto& s=Instance();std::lock_guard guard(s.lock);if(s.token)s.Clear();return GAKU_OK;
        };
        return true;
    }
    bool Connect(const GakuHostApi& host,HWND hwnd,void* session,GakuFinalFrameFn fn,GakuFinalFrameService& api){
        if(!Ensure(host))return false;
        std::lock_guard guard(lock);
        if(token || owner)return false;
        window=hwnd;owner=session;callback=fn;
        api.detach=[](void* p){
            auto& s=Instance();std::lock_guard guard(s.lock);
            if(s.owner==p){s.listening=false;s.callback=nullptr;s.owner=nullptr;}
        };
        listening=true;return true;
    }
    // Called by the game thread after both clients have drained. Loader keeps
    // the original trampoline reserved, so never transfer it across DLLs.
    void ReleaseIdle(){
        if(!target)return;
        {std::lock_guard guard(lock);if(owner || token || listening)return;}
        if(hooks.release(hooks.context,target)==GAKU_OK)target=nullptr;
    }
    void Close(){
        {std::lock_guard guard(lock);Clear();owner=nullptr;callback=nullptr;}
        if(target)hooks.release(hooks.context,target);
        target=nullptr;
    }
};
}
