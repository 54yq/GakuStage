#pragma once
#include <d3d11.h>
#include "StageMovieOverlay.hpp"
#include <d3dcompiler.h>
#include <winrt/base.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include <string>
#include <thread>
#include <semaphore>
#include <functional>
#include "../include/Nvidia/nvEncodeAPI.h"
#pragma comment(lib,"d3dcompiler.lib")
#pragma comment(lib,"d3d11.lib")

namespace GakuStage {
// Game immediate context: CopyResource on the Unity render thread only.
// Keep D3D11 and all NVENC calls on the same worker. Queue GPU work in
// advance; a separate writer only handles completed compressed packets.
class MovieGpu {
    template<class T> using Ptr=winrt::com_ptr<T>;
    struct Surface {
        Ptr<ID3D11Texture2D> send,recv;
        Ptr<IDXGIKeyedMutex> producer,consumer;
        Ptr<ID3D11ShaderResourceView> view;
    };
    struct Transfer {
        Ptr<ID3D11Texture2D> source,send;
        Ptr<IDXGIKeyedMutex> mutex;
        std::atomic<int> state{};
        winrt::handle done{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
        void Copy(ID3D11Texture2D* borrowed=nullptr) noexcept {
            if(mutex->AcquireSync(0,0)!=S_OK){state=-1;SetEvent(done.get());return;}
            Ptr<ID3D11Device> device;
            Ptr<ID3D11DeviceContext> context;
            auto* input=borrowed?borrowed:source.get();
            input->GetDevice(device.put());
            device->GetImmediateContext(context.put());
            context->CopyResource(send.get(),input);
            state=mutex->ReleaseSync(1)==S_OK?1:-1;SetEvent(done.get());
        }
    };
    static constexpr unsigned count=4;
    std::array<Surface,count> surfaces{};
    std::array<std::shared_ptr<Transfer>,count> transfers{};
    Ptr<ID3D11Texture2D> source,dest,staging;
    // Only allocated for FFmpeg pixel input. Direct NVENC stays GPU-resident.
    std::vector<uint8_t> pixels;
    bool CopyPixels(){
        context->CopyResource(staging.get(),dest.get());
        D3D11_MAPPED_SUBRESOURCE data{};
        if(FAILED(context->Map(staging.get(),0,D3D11_MAP_READ,0,&data))){
            error="ffmpeg_pixel_readback";return false;
        }
        const size_t pitch=size_t(w)*4;
        for(unsigned y=0;y<h;++y)
            memcpy(pixels.data()+pitch*y,static_cast<const uint8_t*>(data.pData)+size_t(data.RowPitch)*y,pitch);
        context->Unmap(staging.get(),0);
        return true;
    }
    Ptr<ID3D11Device> device;
    Ptr<ID3D11DeviceContext> context;
    Ptr<ID3D11UnorderedAccessView> output;
    Ptr<ID3D11ComputeShader> transform;
    Ptr<ID3D11SamplerState> sampler;
    MovieOverlayRenderer overlay;
    bool windowInput{},fitClean{},lightSharpen{};
    HMODULE library{};
    NV_ENCODE_API_FUNCTION_LIST nv{};
    void* encoder{};
    static constexpr unsigned depth=6;
    struct Job {
        Ptr<ID3D11Texture2D> input;
        NV_ENC_REGISTERED_PTR registered{};
        NV_ENC_INPUT_PTR mapped{};
        NV_ENC_OUTPUT_PTR stream{};
        winrt::handle done;
        bool bound{};
    };
    // Input surfaces must cover delayed frames as well as normal async work.
    std::vector<Job> jobs;
    winrt::handle eos;
    bool eosBound{};
    std::counting_semaphore<depth> available{depth};
    std::counting_semaphore<depth+1> queued{0};
    std::thread writer;
    std::atomic<bool> closing{},failed{};
    unsigned submitted{},completed{};
    std::atomic<unsigned> published{};
    std::array<std::vector<uint8_t>,depth> packets;
    bool drainError{};
    bool RegisterEvent(winrt::handle& event){
        event.attach(CreateEventW(nullptr,FALSE,FALSE,nullptr));
        if(!event){error="create_event";return false;}
        NV_ENC_EVENT_PARAMS ev{NV_ENC_EVENT_PARAMS_VER};
        ev.completionEvent=event.get();
        return Nv(nv.nvEncRegisterAsyncEvent(encoder,&ev),"register_event");
    }
    void UnregisterEvent(winrt::handle& event){
        NV_ENC_EVENT_PARAMS ev{NV_ENC_EVENT_PARAMS_VER};
        ev.completionEvent=event.get();
        nv.nvEncUnregisterAsyncEvent(encoder,&ev);
    }
    using Sink=std::function<bool(const void*,size_t)>;
    void Output(Sink sink) noexcept {
        unsigned written=0;
        for(;;){
            queued.acquire();
            if(closing && written==published.load())return;
            auto& bytes=packets[written%depth];
            try{
                if(!failed && !sink(bytes.data(),bytes.size()))failed=true;
            }catch(...){failed=true;}
            ++written;
            available.release();
        }
    }
    bool Retire(){
        auto& job=jobs[completed%jobs.size()];
        if(WaitForSingleObject(job.done.get(),5000)!=WAIT_OBJECT_0){
            error="completion_timeout";return false;
        }
        available.acquire();
        auto& bytes=packets[completed%depth];
        NV_ENC_LOCK_BITSTREAM lock{NV_ENC_LOCK_BITSTREAM_VER};
        lock.outputBitstream=job.stream;lock.doNotWait=1;
        if(!Nv(nv.nvEncLockBitstream(encoder,&lock),"lock"))return false;
        const auto* data=static_cast<const uint8_t*>(lock.bitstreamBufferPtr);
        bool copied=false;
        try{bytes.assign(data,data+lock.bitstreamSizeInBytes);copied=true;}
        catch(...){error="packet_allocation";}
        auto unlocked=nv.nvEncUnlockBitstream(encoder,job.stream);
        auto unmapped=nv.nvEncUnmapInputResource(encoder,job.mapped);
        if(unmapped==NV_ENC_SUCCESS)job.mapped=nullptr;
        if(!copied || !Nv(unlocked,"unlock") || !Nv(unmapped,"unmap"))return false;
        ++completed;
        published=completed;
        queued.release();
        return true;
    }
    unsigned w{},h{},fps{};
    bool Nv(NVENCSTATUS status,const char* op){
        if(status==NV_ENC_SUCCESS)return true;
        error=std::string(op)+"="+std::to_string(int(status));
        return false;
    }
    void Dx(HRESULT hr,const char* op){
        if(FAILED(hr)){error=std::string(op)+"="+std::to_string(unsigned(hr));throw hr;}
    }
    void Devices(Ptr<ID3D11Device> game,D3D11_TEXTURE2D_DESC d,bool raw=false){
        if(game->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED){error="single_thread_device";throw E_FAIL;}

        if((!windowInput && !fitClean && (d.Width!=w || d.Height!=h)) || d.SampleDesc.Count!=1 || d.ArraySize!=1 || d.MipLevels!=1){
            error="texture_shape";throw E_INVALIDARG;
        }
        switch(d.Format){
            case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            case DXGI_FORMAT_R8G8B8A8_TYPELESS:d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;break;
            case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            case DXGI_FORMAT_B8G8R8A8_TYPELESS:d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;break;
            default:error="texture_format="+std::to_string(d.Format);throw E_INVALIDARG;
        }
        Ptr<IDXGIAdapter> adapter;
        Dx(game.as<IDXGIDevice>()->GetAdapter(adapter.put()),"adapter");
        DXGI_ADAPTER_DESC desc{};Dx(adapter->GetDesc(&desc),"adapter_desc");
        if(!raw && desc.VendorId!=0x10de){error="adapter_not_nvidia";throw E_FAIL;}
        // Window capture owns the producer context. NVENC and scaling run
        // on a separate device so a slow packet cannot block frame acquisition.
        {
            Dx(D3D11CreateDevice(adapter.get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,context.put()),"encoder_device");
            d.Usage=D3D11_USAGE_DEFAULT;d.CPUAccessFlags=0;
            d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
            d.MiscFlags=D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            for(auto& slot:surfaces){
                Dx(game->CreateTexture2D(&d,nullptr,slot.send.put()),"shared_tex");
                HANDLE shared{};
                Dx(slot.send.as<IDXGIResource>()->GetSharedHandle(&shared),"share");
                Dx(device->OpenSharedResource(shared,__uuidof(ID3D11Texture2D),slot.recv.put_void()),"open");
                slot.producer=slot.send.as<IDXGIKeyedMutex>();
                slot.consumer=slot.recv.as<IDXGIKeyedMutex>();
                Dx(device->CreateShaderResourceView(slot.recv.get(),nullptr,slot.view.put()),"view");
            }
        }
        if(windowInput || fitClean){
            D3D11_SAMPLER_DESC sd{};
            sd.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
            sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxLOD=D3D11_FLOAT32_MAX;
            Dx(device->CreateSamplerState(&sd,sampler.put()),"sampler");
            d.Width=w;d.Height=h;
        }
        d.MiscFlags=0;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        d.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
        Dx(device->CreateTexture2D(&d,nullptr,dest.put()),"encoder_input");
        Dx(device->CreateUnorderedAccessView(dest.get(),nullptr,output.put()),"output_view");
        static constexpr char shader[]=R"(
            Texture2D<float4> src:register(t0);
            RWTexture2D<float4> dst:register(u0);
            [numthreads(16,16,1)] void main(uint3 p:SV_DispatchThreadID){
                uint w,h;src.GetDimensions(w,h);
                if(p.x<w && p.y<h)dst[p.xy]=src.Load(int3(p.x,h-1-p.y,0));
            })";
        static constexpr char windowShader[]=R"(
            Texture2D<float4> src:register(t0);
            RWTexture2D<float4> dst:register(u0);
            SamplerState linearClamp:register(s0);
            [numthreads(16,16,1)] void main(uint3 p:SV_DispatchThreadID){
                uint w,h;dst.GetDimensions(w,h);
                if(p.x<w && p.y<h)dst[p.xy]=src.SampleLevel(linearClamp,(float2(p.xy)+0.5)/float2(w,h),0);
            })";
        // Fit the full clean texture, including non-16:9 photography targets.
        // The clean path is bottom-up, unlike a presented window.
        static constexpr char fittedShader[]=R"(
            Texture2D<float4> lyrics:register(t1);
            cbuffer Gate:register(b0){float aspect;}
#ifdef LIGHT_SHARPEN
            // Output-space 5x5 binomial blur. Shared halo is fetched before
            // masking or lyrics, so their edges never feed the high pass.
            groupshared int luma[20][20];
            static const int weights[5]={1,4,6,4,1};
#endif
            Texture2D<float4> src:register(t0);
            RWTexture2D<float4> dst:register(u0);
            SamplerState linearClamp:register(s0);
            [numthreads(16,16,1)] void main(uint3 p:SV_DispatchThreadID){
                uint w,h,sw,sh;dst.GetDimensions(w,h);src.GetDimensions(sw,sh);
#ifdef LIGHT_SHARPEN
                int2 local=int2(p.xy%16);
                float2 fitSize=float2(sw,sh)*min(float(w)/sw,float(h)/sh);
                for(int i=local.y*16+local.x;i<400;i+=256){
                    int2 q=int2(i%20,i/20);
                    int2 at=clamp(int2(p.xy)-local+q-2,0,int2(w,h)-1);
                    float2 sampleUV=(float2(at)+0.5-0.5*float2(w,h))/fitSize+0.5;
                    sampleUV.y=1.0-sampleUV.y;
                    float3 rgb=src.SampleLevel(linearClamp,sampleUV,0).rgb;
                    luma[q.y][q.x]=int(round(219.0*dot(rgb,float3(0.2126,0.7152,0.0722))));
                }
                GroupMemoryBarrierWithGroupSync();
#endif
                if(p.x>=w || p.y>=h)return;
                // Keep the clean frame's UVs unchanged. Mask output pixels before compositing lyrics.
                float2 size=float2(sw,sh)*min(float(w)/sw,float(h)/sh);
                float2 uv=(float2(p.xy)+0.5-0.5*float2(w,h))/size+0.5;
                uv.y=1.0-uv.y;
                bool masked=abs(2.0*(p.y+0.5)-float(h))*aspect>float(w);
                float4 base=(masked||any(uv<0.0)||any(uv>=1.0))?float4(0,0,0,1):src.SampleLevel(linearClamp,uv,0);
#ifdef LIGHT_SHARPEN
                if(!masked && all(uv>=0.0) && all(uv<1.0)){
                    int sum=0;
                    [unroll] for(int j=0;j<5;j++)
                        [unroll] for(int i=0;i<5;i++)
                            sum+=weights[j]*weights[i]*luma[local.y+j][local.x+i];
                    int detail=luma[local.y+2][local.x+2]-((sum+128)>>8);
                    // Match the 8-bit limited-range unsharp amount in Q16.
                    int delta=(detail*int(0.22*65536.0))>>16;
                    base.rgb=saturate(base.rgb+float(delta)/219.0);
                }
#endif
                float4 label=lyrics.Load(int3(p.xy,0));
                dst[p.xy]=float4(base.rgb*(1-label.a)+label.rgb,1);
            })";
        Ptr<ID3DBlob> code;
        const auto* program=fitClean?fittedShader:windowInput?windowShader:shader;
        const D3D_SHADER_MACRO defines[]={{"LIGHT_SHARPEN","1"},{nullptr,nullptr}};
        Dx(D3DCompile(program,strlen(program),nullptr,lightSharpen?defines:nullptr,nullptr,"main","cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.put(),nullptr),"compile");
        Dx(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,transform.put()),"shader");
    }
    bool Encoder(bool hevc,int cq,unsigned mbps){
        library=LoadLibraryExW(L"nvEncodeAPI64.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto create=library?reinterpret_cast<decltype(&NvEncodeAPICreateInstance)>(
            GetProcAddress(library,"NvEncodeAPICreateInstance")):nullptr;
        if(!create){error="no_driver";return false;}
        nv.version=NV_ENCODE_API_FUNCTION_LIST_VER;
        if(!Nv(create(&nv),"api"))return false;
        NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS open{NV_ENC_OPEN_ENCODE_SESSION_EX_PARAMS_VER};
        open.deviceType=NV_ENC_DEVICE_TYPE_DIRECTX;open.device=device.get();open.apiVersion=NVENCAPI_VERSION;
        if(!Nv(nv.nvEncOpenEncodeSessionEx(&open,&encoder),"session"))return false;
        NV_ENC_INITIALIZE_PARAMS init{NV_ENC_INITIALIZE_PARAMS_VER};
        init.encodeGUID=hevc?NV_ENC_CODEC_HEVC_GUID:NV_ENC_CODEC_H264_GUID;
        init.presetGUID=useP7?NV_ENC_PRESET_P7_GUID:NV_ENC_PRESET_P3_GUID;
        init.tuningInfo=lookahead?NV_ENC_TUNING_INFO_HIGH_QUALITY:NV_ENC_TUNING_INFO_LOW_LATENCY;
        init.encodeWidth=init.darWidth=w;init.encodeHeight=init.darHeight=h;
        init.frameRateNum=fps;init.frameRateDen=1;init.enablePTD=1;
        NV_ENC_PRESET_CONFIG preset{NV_ENC_PRESET_CONFIG_VER};
        preset.presetCfg.version=NV_ENC_CONFIG_VER;
        if(!Nv(nv.nvEncGetEncodePresetConfigEx(encoder,init.encodeGUID,init.presetGUID,init.tuningInfo,&preset),"preset"))return false;
        auto& cfg=preset.presetCfg;
        cfg.frameIntervalP=1;cfg.gopLength=fps*2;
        auto& rc=cfg.rcParams;
        if(lookahead){
            NV_ENC_CAPS_PARAM query{NV_ENC_CAPS_PARAM_VER};
            query.capsToQuery=NV_ENC_CAPS_SUPPORT_LOOKAHEAD;
            int supported=0;
            if(!Nv(nv.nvEncGetEncodeCaps(encoder,init.encodeGUID,&query,&supported),"lookahead_caps"))return false;
            if(!supported)lookahead=0;
            rc.multiPass=NV_ENC_TWO_PASS_FULL_RESOLUTION;
        }
        rc.enableLookahead=lookahead!=0;rc.lookaheadDepth=uint16_t(lookahead);rc.zeroReorderDelay=!lookahead;
        jobs.resize(depth+lookahead);
        rc.rateControlMode=NV_ENC_PARAMS_RC_VBR;rc.targetQuality=uint8_t(cq);
        rc.averageBitRate=rc.maxBitRate=0;
        if(mbps){
            rc.rateControlMode=peakMbps?NV_ENC_PARAMS_RC_VBR:NV_ENC_PARAMS_RC_CBR;
            rc.targetQuality=rc.targetQualityLSB=0;
            rc.averageBitRate=mbps*1000000u;
            rc.maxBitRate=(peakMbps?peakMbps:mbps)*1000000u;
            rc.vbvBufferSize=rc.maxBitRate;
        }
        if(hevc)cfg.encodeCodecConfig.hevcConfig.repeatSPSPPS=1;
        else cfg.encodeCodecConfig.h264Config.repeatSPSPPS=1;
        auto& vui=hevc?cfg.encodeCodecConfig.hevcConfig.hevcVUIParameters:cfg.encodeCodecConfig.h264Config.h264VUIParameters;
        vui.videoSignalTypePresentFlag=vui.colourDescriptionPresentFlag=1;
        vui.videoFormat=NV_ENC_VUI_VIDEO_FORMAT_UNSPECIFIED;vui.videoFullRangeFlag=0;
        vui.colourPrimaries=NV_ENC_VUI_COLOR_PRIMARIES_BT709;
        vui.transferCharacteristics=NV_ENC_VUI_TRANSFER_CHARACTERISTIC_BT709;
        vui.colourMatrix=NV_ENC_VUI_MATRIX_COEFFS_BT709;
        NV_ENC_CAPS_PARAM caps{NV_ENC_CAPS_PARAM_VER};
        caps.capsToQuery=NV_ENC_CAPS_ASYNC_ENCODE_SUPPORT;
        int async=0;
        if(!Nv(nv.nvEncGetEncodeCaps(encoder,init.encodeGUID,&caps,&async),"async_caps"))return false;
        if(!async){error="async_unsupported";return false;}
        init.enableEncodeAsync=1;
        init.encodeConfig=&cfg;
        if(!Nv(nv.nvEncInitializeEncoder(encoder,&init),"initialize"))return false;
        D3D11_TEXTURE2D_DESC desc{};
        dest->GetDesc(&desc);
        for(auto& job:jobs){
            Dx(device->CreateTexture2D(&desc,nullptr,job.input.put()),"async_input");
            NV_ENC_REGISTER_RESOURCE reg{NV_ENC_REGISTER_RESOURCE_VER};
            reg.resourceType=NV_ENC_INPUT_RESOURCE_TYPE_DIRECTX;reg.resourceToRegister=job.input.get();
            reg.width=w;reg.height=h;reg.bufferFormat=NV_ENC_BUFFER_FORMAT_ABGR;
            if(!Nv(nv.nvEncRegisterResource(encoder,&reg),"register"))return false;
            job.registered=reg.registeredResource;
            NV_ENC_CREATE_BITSTREAM_BUFFER bits{NV_ENC_CREATE_BITSTREAM_BUFFER_VER};
            if(!Nv(nv.nvEncCreateBitstreamBuffer(encoder,&bits),"bitstream"))return false;
            job.stream=bits.bitstreamBuffer;
            if(!(job.bound=RegisterEvent(job.done)))return false;
        }
        eosBound=RegisterEvent(eos);
        return eosBound;
    }
public:
    std::string error;
    bool useP7{};
    unsigned peakPending{},lookahead{},peakMbps{};
    MovieGpu()=default;
    MovieGpu(const MovieGpu&)=delete;
    ~MovieGpu(){
        if(encoder){
            Finish();
            if(eosBound)UnregisterEvent(eos);
            for(auto& job:jobs){
                if(job.bound)UnregisterEvent(job.done);
                if(job.mapped)nv.nvEncUnmapInputResource(encoder,job.mapped);
                if(job.stream)nv.nvEncDestroyBitstreamBuffer(encoder,job.stream);
                if(job.registered)nv.nvEncUnregisterResource(encoder,job.registered);
            }
            nv.nvEncDestroyEncoder(encoder);
        }
        if(library)FreeLibrary(library);
    }
    bool Open(ID3D11Texture2D* texture,unsigned width,unsigned height,unsigned rate,bool hevc,int cq,bool window=false,unsigned mbps=0,bool fit=false,bool offline=false,unsigned peak=0,bool p7=false,bool sharpen=false){
        peakMbps=peak;
        useP7=offline && hevc && p7;
        lightSharpen=sharpen && useP7 && !window;
        // NVENC limits lookahead to 31 minus B frames (frameIntervalP = 1).
        lookahead=useP7?31:offline?16:0;
        windowInput=window;fitClean=(fit || lightSharpen) && !window;
        source.copy_from(texture);w=width;h=height;fps=rate;
        Ptr<ID3D11Device> game;texture->GetDevice(game.put());
        D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
        return OpenDevice(game,desc,hevc,cq,mbps);
    }
    bool Raw()const{return bool(staging);}
    const std::vector<uint8_t>& Pixels()const{return pixels;}
    bool OpenRaw(Ptr<ID3D11Device> game,D3D11_TEXTURE2D_DESC desc,unsigned width,unsigned height,bool window,bool fit){
        windowInput=window;fitClean=(fit || lightSharpen) && !window;w=width;h=height;
        try{
            Devices(game,desc,true);
            dest->GetDesc(&desc);
            desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=desc.MiscFlags=0;
            desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            Dx(device->CreateTexture2D(&desc,nullptr,staging.put()),"ffmpeg_staging");
            pixels.resize(size_t(w)*h*4);
            return true;
        }catch(...){if(error.empty())error="readback_device";return false;}
    }
    bool OpenRaw(ID3D11Texture2D* texture,unsigned width,unsigned height,bool fit,bool sharpen=false){
        lightSharpen=sharpen;
        source.copy_from(texture);
        Ptr<ID3D11Device> game;texture->GetDevice(game.put());
        D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
        return OpenRaw(game,desc,width,height,false,fit);
    }
    bool OpenFinal(Ptr<ID3D11Device> game,D3D11_TEXTURE2D_DESC desc,unsigned width,unsigned height,unsigned rate,bool hevc,unsigned mbps,int cq=0,unsigned peak=0){
        peakMbps=peak;
        w=width;h=height;fps=rate;windowInput=true;
        return OpenDevice(game,desc,hevc,cq?cq:(hevc?14:18),mbps);
    }
    bool OpenDevice(Ptr<ID3D11Device> game,D3D11_TEXTURE2D_DESC desc,bool hevc,int cq,unsigned mbps){
        try{Devices(game,desc);return Encoder(hevc,cq,mbps);}
        catch(...){if(error.empty())error="device_exception";return false;}
    }
    std::shared_ptr<Transfer> Start(unsigned index){
        auto& s=surfaces[index%count];
        auto t=std::make_shared<Transfer>();
        t->source=source;t->send=s.send;t->mutex=s.producer;
        transfers[index%count]=t;return t;
    }
    bool SetOverlay(const MovieOverlay& layer){
        try{if(fitClean)overlay.Update(device.get(),w,h,layer);return true;}
        catch(...){error="overlay HRESULT "+std::to_string(winrt::to_hresult().value);return false;}
    }
    bool Receive(unsigned index){
        if(windowInput || fitClean){
            auto* state=sampler.get();
            context->CSSetSamplers(0,1,&state);
        }
        auto t=std::move(transfers[index%count]);
        if(!t){error="missing_ticket";return false;}
        if(!t->state)WaitForSingleObject(t->done.get(),1500);
        if(t->state!=1){error=t->state?"transfer_busy":"render_timeout";return false;}
        auto& slot=surfaces[index%count];
        if(slot.consumer->AcquireSync(1,1000)!=S_OK){error="gpu_timeout";return false;}
        Transform(slot.view.get());
        if(slot.consumer->ReleaseSync(0)!=S_OK){error="release";return false;}
        return !staging || CopyPixels();
    }
    void Transform(ID3D11ShaderResourceView* srv){
        auto* uav=output.get();
        context->CSSetShader(transform.get(),nullptr,0);
        context->CSSetShaderResources(0,1,&srv);
        context->CSSetUnorderedAccessViews(0,1,&uav,nullptr);
        if(fitClean)overlay.Bind(context.get(),true);
        context->Dispatch((w+15)/16,(h+15)/16,1);
        if(fitClean)overlay.Bind(context.get(),false);
        srv=nullptr;uav=nullptr;
        context->CSSetShaderResources(0,1,&srv);
        context->CSSetUnorderedAccessViews(0,1,&uav,nullptr);
    }
    void StartOutput(Sink sink){
        writer=std::thread(&MovieGpu::Output,this,std::move(sink));
    }
    bool Finish(){
        if(!writer.joinable())return !failed;
        NV_ENC_PIC_PARAMS pic{NV_ENC_PIC_PARAMS_VER};
        pic.encodePicFlags=NV_ENC_PIC_FLAG_EOS;
        pic.completionEvent=eos.get();
        const auto result=nv.nvEncEncodePicture(encoder,&pic);
        while(!drainError && completed<submitted){
            if(!Retire())drainError=true;
        }
        closing=true;
        queued.release();
        writer.join();
        if(result!=NV_ENC_SUCCESS || WaitForSingleObject(eos.get(),5000)!=WAIT_OBJECT_0){
            error="flush_failed";return false;
        }
        if(drainError || completed!=submitted)return false;
        if(failed){error="write_bitstream";return false;}
        return true;
    }
    bool Encode(unsigned index){
        if(!writer.joinable() || closing)return false;
        if(failed){error="async_output_failed";return false;}
        // Do not wait on the frame we just submitted. Reclaim only the oldest
        // slot once all input surfaces have been handed to NVENC.
        if(submitted-completed==jobs.size() && !Retire()){drainError=true;return false;}
        const auto seq=submitted;
        auto& job=jobs[seq%jobs.size()];
        // Keep the current image intact for CFR repeats while NVENC owns its own copy.
        context->CopyResource(job.input.get(),dest.get());
        NV_ENC_MAP_INPUT_RESOURCE map{NV_ENC_MAP_INPUT_RESOURCE_VER};
        map.registeredResource=job.registered;
        if(!Nv(nv.nvEncMapInputResource(encoder,&map),"map"))return false;
        job.mapped=map.mappedResource;
        NV_ENC_PIC_PARAMS pic{NV_ENC_PIC_PARAMS_VER};
        pic.inputBuffer=map.mappedResource;pic.bufferFmt=map.mappedBufferFmt;
        pic.inputWidth=w;pic.inputHeight=h;pic.outputBitstream=job.stream;
        pic.completionEvent=job.done.get();
        pic.pictureStruct=NV_ENC_PIC_STRUCT_FRAME;pic.inputTimeStamp=index;pic.frameIdx=index;
        auto result=nv.nvEncEncodePicture(encoder,&pic);
        if(result!=NV_ENC_ERR_NEED_MORE_INPUT && !Nv(result,"encode")){
            nv.nvEncUnmapInputResource(encoder,job.mapped);job.mapped=nullptr;return false;
        }
        ++submitted;
        peakPending=(std::max)(peakPending,seq+1-completed);
        return true;
    }
};
}
