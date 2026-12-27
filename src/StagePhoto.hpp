#pragma once
#include "StagePresent.hpp"
#include "../include/ScreenshotManager/WicImageWriter.hpp"
#include <future>
#include "StageCaptureDirectory.hpp"
#include <wincrypt.h>
#pragma comment(lib,"crypt32.lib")

namespace GakuStage {
class StagePhoto {
    friend class StageCoverUpdates;
    friend struct PhotoTest;
    friend class MotionCapture;
    const wchar_t* filePrefix=L"Stage";
    friend class StageMovie;
    friend class MovieReadback;
    using Service=GakuScreenshotServiceV1;
    enum class Phase { Idle, Requested, Waiting, Ready, Saving, Saved, Failed };
    Phase phase{};
    bool clean{}, saveDirect{}, buildPreview{true};
    std::string stage, preview;
    std::filesystem::path folder, saved;
    const char* failure="";
    uint64_t token{}, deadline{};
    int serial{};
    unsigned w{},h{},pw{},ph{};
    std::vector<uint8_t> pixels;
    std::future<bool> worker;
    void* provider{};

    static bool Valid(unsigned x,unsigned y) {
        return x && y && x<=16384 && y<=16384 && uint64_t(x)*y<=33554432;
    }
    decltype(&StagePresent::Capture) capture=StagePresent::Capture;
    void Fail(const char* reason) {
        phase=Phase::Failed; failure=reason;
        std::vector<uint8_t>().swap(pixels); preview.clear();
    }
    // Use the existing presentation target. No Camera.Render, UI toggles, or Director calls.
    using Allocate=void*(*)(void*);
    void* staging{},*destroyStaging{};
    void ReleaseReadback(UnityIl2CppBridge& il) {
        if(!staging)return;
        if(auto* temp=il.gcTarget(staging)){
            void* remove[]{temp};
            il.Invoke(destroyStaging,nullptr,remove);
        }
        il.gcFree(staging);staging=nullptr;
    }
    bool ReadClean(UnityIl2CppBridge& il,void* rt,Allocate create=nullptr,bool reuse=false) {
        if(!rt || !il.ready || !il.OnRuntimeThread()) return false;
        auto* render=il.FindClass("UnityEngine","RenderTexture");
        auto* texture=il.FindClass("UnityEngine","Texture2D");
        auto* object=il.FindClass("UnityEngine","Object");
        if(!create) create=il.objectNew;
        if(!render || !texture || !object || !create) return false;
        auto get=il.classGetMethod(render,"get_active",0);
        auto set=il.classGetMethod(render,"set_active",1);
        // Use the unambiguous RGBA32 overload. The four-argument overload
        // can also mean GraphicsFormat + TextureCreationFlags.
        auto ctor=il.classGetMethod(texture,".ctor",2);
        auto read=il.classGetMethod(texture,"ReadPixels",4);
        if(!read) read=il.classGetMethod(texture,"ReadPixels",3);
        auto colors=il.classGetMethod(texture,"GetPixels32",1);
        if(!colors) colors=il.classGetMethod(texture,"GetPixels32",0);
        void* raw=nullptr;
        auto generic=reinterpret_cast<bool(*)(void*)>(GetProcAddress(GetModuleHandleW(L"GameAssembly.dll"),"il2cpp_method_is_generic"));
        if(generic && il.classGetMethods && il.methodGetName && il.methodGetParamCount) {
            void* iter=nullptr;
            while(auto* m=il.classGetMethods(texture,&iter)) {
                auto* name=il.methodGetName(m);
                if(name && !strcmp(name,"GetRawTextureData") && !generic(m) && !il.methodGetParamCount(m)){ raw=m;break; }
            }
        }
        auto destroy=il.classGetMethod(object,"Destroy",1);
        if(!get || !set || !ctor || !read || (!raw && !colors) || !destroy || !il.arrayLength ||
           !il.ReadBool(il.classGetMethod(render,"IsCreated",0),rt)) return false;
        w=il.ReadValue<unsigned>(il.classGetMethod(render,"get_width",0),rt);
        h=il.ReadValue<unsigned>(il.classGetMethod(render,"get_height",0),rt);
        if(!Valid(w,h)) return false;
        pixels.resize(size_t(w)*h*4);
        void* ex=nullptr;
        auto* previous=il.runtimeInvoke(get,nullptr,nullptr,&ex);
        if(ex) return false;
        struct Pin {
            UnityIl2CppBridge& il;
            void* handle;
            ~Pin(){if(handle)il.gcFree(handle);}
        } old{il,previous ? il.gcNew(previous,false) : nullptr};
        if(previous && !old.handle) return false;
        auto* temp=staging ? il.gcTarget(staging) : create(texture);
        if(!temp) return false;
        auto* pin=staging ? staging : il.gcNew(temp,false);
        if(!pin) return false;
        int zero=0;
        bool mip=false;
        void* args[]{&w,&h};
        bool created=staging || il.InvokeSetter(ctor,temp,args);
        bool ok=false;
        if(created) {
            void* target[]{rt};
            il.runtimeInvoke(set,nullptr,target,&ex);
            if(!ex && il.Invoke(get,nullptr)==rt) {
                float rect[]{0,0,float(w),float(h)};
                void* readArgs[]{rect,&zero,&zero,&mip};
                ok=il.InvokeSetter(read,temp,readArgs);
            }
            void* restore[]{previous};
            ex=nullptr;
            il.runtimeInvoke(set,nullptr,restore,&ex);
            ok=ok && !ex && il.Invoke(get,nullptr)==previous;
            void* level[]{&zero};
            auto* data=ok && raw ? il.Invoke(raw,temp) : nullptr;
            if(data) ok=il.arrayLength(data)>=pixels.size();
            else {
                data=ok && colors ? il.Invoke(colors,temp,level) : nullptr;
                ok=data && il.arrayLength(data)==size_t(w)*h;
            }
            if(ok) Flip(static_cast<const uint8_t*>(data)+32);
            if(reuse){staging=pin;destroyStaging=destroy;return ok;}
            void* remove[]{temp};
            il.Invoke(destroy,nullptr,remove);
        }
        il.gcFree(pin);
        return ok;
    }
    void Flip(const uint8_t* bottom) {
        for(unsigned y=0;y<h;++y)
            memcpy(pixels.data()+size_t(y)*4*w,bottom+size_t(h-1-y)*4*w,size_t(w)*4);
    }
    // CF_DIB uses bottom-up BGRX rows. Keep the original RGBA frame for PNG or another copy.
    void FillDib(BITMAPINFOHEADER* header) const {
        *header = {};
        header->biSize = sizeof(*header);
        header->biWidth = w;
        header->biHeight = h;
        header->biPlanes = 1;
        header->biBitCount = 32;
        header->biCompression = BI_RGB;
        auto dst = reinterpret_cast<uint8_t*>(header + 1);
        for (unsigned y=0; y<h; ++y) {
            auto src = pixels.data() + size_t(h-1-y)*w*4;
            for (unsigned x=0; x<w; ++x, src+=4, dst+=4) {
                dst[0]=src[2]; dst[1]=src[1]; dst[2]=src[0]; dst[3]=255;
            }
        }
    }
    const char* CopyImage() const {
        if (phase!=Phase::Ready || !w || !h || pixels.size()!=size_t(w)*h*4)
            return "预览已过期，请重新取帧。";
        auto mem=GlobalAlloc(GMEM_MOVEABLE,sizeof(BITMAPINFOHEADER)+pixels.size());
        auto header=mem ? static_cast<BITMAPINFOHEADER*>(GlobalLock(mem)) : nullptr;
        if (!header) {
            if (mem) GlobalFree(mem);
            return "复制图片所需内存不足。";
        }
        FillDib(header);
        GlobalUnlock(mem);
        // EmptyClipboard requires a non-null owner for SetClipboardData.
        HWND owner=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
        bool ok=false;
        if (owner && OpenClipboard(owner)) {
            ok=EmptyClipboard() && SetClipboardData(CF_DIB,mem);
            CloseClipboard();
        }
        if (owner) DestroyWindow(owner);
        if (ok) return nullptr;
        GlobalFree(mem);
        return "无法写入剪贴板，请稍后重试。";
    }
    void MakePreview() {
        if(saveDirect && !buildPreview){Save();return;}
        double scale=std::min({1.,640./w,420./h});
        pw=std::max(1u,unsigned(w*scale)); ph=std::max(1u,unsigned(h*scale));
        std::vector<uint8_t> thumb(pw*ph*4);
        for(unsigned y=0;y<ph;++y) for(unsigned x=0;x<pw;++x) {
            auto i=(y*pw+x)*4;
            auto j=((y*h/ph)*w+x*w/pw)*4;
            memcpy(&thumb[i],&pixels[j],3); thumb[i+3]=255;
        }
        DWORD n=0;
        constexpr DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
        CryptBinaryToStringA(thumb.data(),DWORD(thumb.size()),flags,nullptr,&n);
        preview.resize(n);
        if(!n || !CryptBinaryToStringA(thumb.data(),DWORD(thumb.size()),flags,preview.data(),&n)) {
            Fail("预览生成失败"); return;
        }
        preview.resize(n);
        phase=Phase::Ready;
        if(saveDirect) Save();
    }
    void Save() {
        SYSTEMTIME t{}; GetLocalTime(&t);
        wchar_t name[128]{};
        swprintf_s(name,L"%s-%04u%02u%02u-%02u%02u%02u-%03u-%s-%d.png",
            filePrefix,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,clean?L"clean":L"game",serial);
        saved=folder/name;
        worker=std::async(std::launch::async,[buf=std::move(pixels),path=saved,x=w,y=h]{
            return ScreenshotManager::WicWriter::WritePngRgba(path,x,y,buf.data(),false);
        });
        phase=Phase::Saving;
    }
    void FinishWrite() {
        if(phase!=Phase::Saving || worker.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        try { if(worker.get()){phase=Phase::Saved;return;} } catch(...) {}
        Fail("PNG 保存失败，请检查目录权限和可用空间。");
    }
public:
    bool Busy() {
        FinishWrite();
        return phase==Phase::Requested || phase==Phase::Waiting || phase==Phase::Saving;
    }
    void Close(const GakuHostApi& host) {
        if(phase==Phase::Waiting) {
            Service s{};
            if(capture(host,s) && s.context==provider) s.cancelPresentCapture(s.context);
        }
        if(phase==Phase::Saving) worker.wait();
        phase=Phase::Idle;
        std::vector<uint8_t>().swap(pixels); preview.clear();
    }
    void Tick(const GakuHostApi& host,UnityIl2CppBridge& il,NativePerformance& performance,const std::string& current,bool loaded,
              void* borrowedTarget=nullptr) {
        if(phase!=Phase::Requested && phase!=Phase::Waiting) return;
        try {
            if(!loaded || current!=stage || GetTickCount64()>deadline) {
                Close(host); Fail("取帧超时或舞台已切换，请重试。"); return;
            }
            if(clean) {
                if(!ReadClean(il,borrowedTarget?borrowedTarget:performance.PhotoTarget(il))) { Fail("当前机位没有可读取的独立演出纹理，请切换到原演出镜头。");return; }
                MakePreview();return;
            }
            Service s{};
            if(!capture(host,s)){Fail("当前无法获取游戏画面。");return;}
            if(phase==Phase::Requested) {
                GakuScreenshotCapabilitiesV1 caps{};
                caps.structSize=sizeof(caps);caps.abiVersion=GAKU_SCREENSHOT_VERSION;
                if(s.getCapabilities(s.context,&caps)!=GAKU_OK || !caps.runtimeReady || !Valid(caps.windowWidth,caps.windowHeight)){
                    Fail("游戏窗口尺寸不可用，请恢复窗口后重试。");return;
                }
                w=caps.windowWidth;h=caps.windowHeight;
                pixels.resize(size_t(w)*h*4);
                token=(uint64_t(0x5354)<<48)|uint64_t(serial);
                if(s.armPresentCapture(s.context,token,w,h,GAKU_PIXEL_RGBA8_SRGB_TOPDOWN)!=GAKU_OK){
                    Fail("无法读取游戏输出，请检查游戏窗口是否可用。");return;
                }
                provider=s.context;
                phase=Phase::Waiting;return;
            }
            GakuScreenshotFrameInfoV1 info{};
            uint64_t got{};
            char error[256]{};
            if(provider!=s.context || s.consumePresentCapture(s.context,&got,pixels.data(),pixels.size(),&info,error,sizeof(error))!=GAKU_OK){
                Fail("游戏画面读取失败，请确认窗口尺寸没有变化。");return;
            }
            if(!got) return;
            if(got!=token || info.width!=w || info.height!=h || info.rowPitch!=4*w){
                Fail("画面来源或尺寸发生变化，已取消。");return;
            }
            MakePreview();
        } catch(...) { Fail("截图资源不足或服务异常。"); }
    }
    const char* Request(const GakuMotion::jsonlite::Value* args,const std::wstring& plugins,const std::string& current,
                        bool loaded,std::string& result) {
        if(!args) return "缺少拍摄参数。";
        FinishWrite();
        auto op=args->StringPath("op","");
        int id=args->IntPath("id",0);
        if(op=="take") {
            if(!loaded || plugins.empty()) return "请先接入舞台。";
            if(phase==Phase::Requested || phase==Phase::Waiting || phase==Phase::Saving) return "正在处理上一张照片。";
            clean=args->BoolPath("clean",false);saveDirect=args->BoolPath("save",false);
            stage=current;folder=StageCaptureDirectory::Get(plugins,false);
            saved.clear();preview.clear();failure="";++serial;
            phase=Phase::Requested;deadline=GetTickCount64()+4000;
        } else if(id!=serial || !id) return "预览已过期，请重新取帧。";
        else if(op=="copy") {
            if (auto error=CopyImage()) return error;
            result="{\"copied\":true}";
            return nullptr;
        } else if(op=="save" && phase==Phase::Ready) {
            try{folder=StageCaptureDirectory::Get(plugins,false);Save();}catch(...){Fail("无法启动保存任务。");}
        } else if(op=="release" && (phase==Phase::Ready || phase==Phase::Saved)){
            std::vector<uint8_t>().swap(pixels); preview.clear();phase=Phase::Idle;
        } else if(op=="chunk") {
            int offset=args->IntPath("offset",-1);
            if(offset<0 || size_t(offset)>=preview.size())return "预览已过期。";
            result="{\"data\":\""+preview.substr(offset,32768)+"\"}";return nullptr;
        } else if(op=="open" && phase==Phase::Saved) {
            ShellExecuteW(nullptr,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        }
        if(phase==Phase::Failed)return failure;
        auto path=saved.u8string();
        result="{\"id\":"+std::to_string(serial)+",\"state\":\""+
            (phase==Phase::Ready?"ready":phase==Phase::Saved?"saved":phase==Phase::Idle?"idle":"busy")+
            "\",\"width\":"+std::to_string(w)+",\"height\":"+std::to_string(h)+
            ",\"pw\":"+std::to_string(pw)+",\"ph\":"+std::to_string(ph)+",\"size\":"+std::to_string(preview.size())+
            ",\"path\":"+ExternalPackages::JsonString(std::string(path.begin(),path.end()))+"}";
        return nullptr;
    }
};
}
