#include <Windows.h>
#include "../src/StageMovieGpu.hpp"
#include <fstream>
#include <cstdio>
int main(){
    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    winrt::check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,device.put(),nullptr,context.put()));
    auto clip=_wgetenv(L"STAGE_GPU_CLIP");
    const bool offline=_wgetenv(L"STAGE_GPU_OFFLINE")!=nullptr;
    const bool bili=_wgetenv(L"STAGE_GPU_BILI")!=nullptr;
    const bool sharpen=bili && _wgetenv(L"STAGE_GPU_SHARPEN")!=nullptr;
    const bool compact=sharpen && _wgetenv(L"STAGE_GPU_BILI60")!=nullptr;
    const unsigned peak=compact?90:bili?120:_wgetenv(L"STAGE_GPU_VBR")?100:0;
    const unsigned mbps=compact?60:bili?80:peak || _wgetenv(L"STAGE_GPU_CBR")?60:0;
    const int custom=_wgetenv(L"STAGE_GPU_CQ")?11:0;
    const bool fourK=_wgetenv(L"STAGE_GPU_4K")!=nullptr;
    for(bool local:{false,true})for(bool hevc:{true,false}){
        if(bili && (!hevc || local))continue;
        D3D11_TEXTURE2D_DESC d{};
        d.Width=(local||fourK)?3840:2560;d.Height=(local||fourK)?2160:1440;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        d.Format=hevc?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_B8G8R8A8_UNORM;
        d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        winrt::com_ptr<ID3D11Texture2D> texture;
        std::vector<unsigned> data(d.Width*d.Height);
        for(unsigned y=0;y<d.Height;++y)for(unsigned x=0;x<d.Width;++x){
            auto color=(x<d.Width/2)?(y<d.Height/2?0xff0000ffu:0xffff0000u):(y<d.Height/2?0xff00ff00u:0xffffffffu);
            if(!hevc)color=(color&0xff00ff00)|((color&255)<<16)|((color>>16)&255);
            data[y*d.Width+x]=color;
        }
        auto sample=_wgetenv(L"STAGE_GPU_SAMPLE");
        if(bili && sample){
            std::ifstream input(sample,std::ios::binary);
            if(!input.read(reinterpret_cast<char*>(data.data()),data.size()*4))return 10;
        }
        D3D11_SUBRESOURCE_DATA pixels{data.data(),d.Width*4,0};
        winrt::check_hresult(device->CreateTexture2D(&d,&pixels,texture.put()));

        if(bili && sample){
            GakuStage::MovieGpu raw;
            if(!raw.OpenRaw(texture.get(),d.Width,d.Height,false,sharpen)){
                printf("sample open failed %s\n",raw.error.c_str());return 11;
            }
            raw.Start(0)->Copy();
            if(!raw.Receive(0))return 12;
            const auto& rgba=raw.Pixels();
            std::ofstream frame(sharpen?"enhanced.rgba":"standard.rgba",std::ios::binary);
            if(!frame.write(reinterpret_cast<const char*>(rgba.data()),rgba.size()))return 13;
            GakuStage::MovieOverlay layer;
            layer.aspect=2.4f;
            if(!raw.SetOverlay(layer))return 14;
            raw.Start(1)->Copy();
            if(!raw.Receive(1))return 15;
            if(sharpen){
                for(unsigned i=0;i<d.Width*4;++i)
                    if(rgba[i]!=(i%4==3?255:0))return 16;
            }
        }
        std::vector<winrt::com_ptr<ID3D11Texture2D>> scene;
        if(clip){
            if(local!=fourK || !hevc)continue;
            std::ifstream frames(clip,std::ios::binary);
            scene.resize(fourK?30:60);
            for(auto& image:scene){
                if(!frames.read(reinterpret_cast<char*>(data.data()),data.size()*4))return 4;
                winrt::check_hresult(device->CreateTexture2D(&d,&pixels,image.put()));
            }
        }
        if(_wgetenv(L"STAGE_GPU_FLUSH")){
            for(unsigned frames:{0u,1u,5u,7u,13u}){
                GakuStage::MovieGpu shortJob;
                unsigned packets=0;
                if(!shortJob.Open(texture.get(),fourK?3840:2560,fourK?2160:1440,120,hevc,custom?custom:(hevc?14:18),local,mbps,false,offline,peak,bili,sharpen))return 6;
                const bool fail=frames==13;
                shortJob.StartOutput([&](const void*,size_t size){++packets;return size && !fail;});
                for(unsigned i=0;i<frames;++i){
                    shortJob.Start(i)->Copy();
                    if(!shortJob.Receive(i) || !shortJob.Encode(i)){
                        if(!fail)return 7;
                        break;
                    }
                }
                if(shortJob.Finish()==fail || packets!=(fail?1u:frames))return 8;
            }
            printf("flush 0/1/5/7 and sink error: window=%d hevc=%d OK\n",local,hevc);
            continue;
        }
        std::ofstream output(std::string(clip?"scene":local?"window":"test")+(hevc?".hevc":".h264"),std::ios::binary);
        GakuStage::MovieGpu gpu;
        if(!gpu.Open(texture.get(),fourK?3840:2560,fourK?2160:1440,120,hevc,custom?custom:(hevc?14:18),local,mbps,false,offline,peak,bili,sharpen)){
            printf("open failed %s\n",gpu.error.c_str());return 2;
        }
        gpu.StartOutput([&](const void* bytes,size_t size){
            return bool(output.write(static_cast<const char*>(bytes),size));
        });
        auto start=GetTickCount64();
        for(unsigned i=0;i<(clip?600:240);++i){
            if(clip)context->CopyResource(texture.get(),scene[i%scene.size()].get());
            gpu.Start(i)->Copy();
            if(!gpu.Receive(i) || !gpu.Encode(i)){
                printf("frame %u %s\n",i,gpu.error.c_str());return 3;
            }

        }
        if(!gpu.Finish()){printf("flush: %s\n",gpu.error.c_str());return 5;}
        if(gpu.useP7!=bili || gpu.lookahead!=(bili?31u:offline?16u:0u) || gpu.peakPending!=6+gpu.lookahead)return 9;
        printf("pending=%u ",gpu.peakPending);
        printf("%s %d frames %llu ms\n",hevc?"hevc":"h264",clip?600:240,GetTickCount64()-start);
    }
}
